"""设备屏蔽规则引擎的 C++ 单元测试。

直接编译并运行 src/DeviceFilter.cpp，验证规则合法性校验、容器扩散边界、
系统通用服务识别以及跨协议匹配（包含 SteamInput/XInput 实例匹配与真实源规则保留）。
"""

from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <windows.h>
#include <cguid.h>
#include <initguid.h>
#include <devpkey.h>
#include "DeviceFilter.h"
#include "rapidjson/document.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

bool g_highResTimerActive = false;

namespace {

GUID MakeTestGuid(uint32_t d1) {
    GUID g = {};
    g.Data1 = d1;
    g.Data2 = 0x1234;
    g.Data3 = 0x5678;
    g.Data4[0] = 0xAB;
    g.Data4[7] = 0xCD;
    return g;
}

void TestRuleValidationAndDeserialization() {
    auto parseRule = [](const char* json, DeviceFilterRule& out) -> bool {
        rapidjson::Document d;
        d.Parse(json);
        assert(!d.HasParseError());
        return DeviceFilter::DeserializeRuleFromJson(d, out);
    };

    DeviceFilterRule rule;
    // 无效 mode 必须拒绝
    assert(!parseRule(R"({"id":"r1","mode":"unknown_mode","service":"vigembus"})", rule));
    // 缺少必填匹配字段必须拒绝
    assert(!parseRule(R"({"id":"r2","mode":"service","service":""})", rule));
    assert(!parseRule(R"({"id":"r3","mode":"vid_pid","vendorId":0,"productId":1})", rule));
    assert(!parseRule(R"({"id":"r4","mode":"instance","instanceId":""})", rule));
    assert(!parseRule(R"({"id":"r5","mode":"container","containerId":""})", rule));
    assert(!parseRule(R"({"id":"r6","mode":"ancestor","ancestorInstanceId":""})", rule));

    // 合法规则应通过
    assert(parseRule(R"({"id":"vid_pid_045e_028e","mode":"vid_pid","vendorId":1118,"productId":654,"label":"Xbox"})", rule));
    assert(rule.vendorId == 0x045E && rule.productId == 0x028E && rule.enabled);
}

void TestContainerPropagationPolicy() {
    DeviceFilterRule vidPidAll;
    vidPidAll.id = "r_vp";
    vidPidAll.mode = "vid_pid";
    vidPidAll.vendorId = 0x045E;
    vidPidAll.matchUsage = false;
    assert(DeviceFilter::ShouldPropagateRuleToContainer(vidPidAll));

    DeviceFilterRule vidPidUsage = vidPidAll;
    vidPidUsage.matchUsage = true;
    assert(!DeviceFilter::ShouldPropagateRuleToContainer(vidPidUsage));

    DeviceFilterRule instRule;
    instRule.id = "r_inst";
    instRule.mode = "instance";
    instRule.instanceId = "HID\\VID_045E&PID_028E\\1";
    assert(!DeviceFilter::ShouldPropagateRuleToContainer(instRule));

    DeviceFilterRule svcRule;
    svcRule.id = "r_svc";
    svcRule.mode = "service";
    svcRule.service = "ViGEmBus";
    assert(DeviceFilter::ShouldPropagateRuleToContainer(svcRule));
}

void TestSystemGenericServiceDetection() {
    assert(DeviceFilter::IsSystemGenericService("HidUsb"));
    assert(DeviceFilter::IsSystemGenericService("usbccgp"));
    assert(DeviceFilter::IsSystemGenericService("USBHUB3"));
    assert(DeviceFilter::IsSystemGenericService("xinputhid"));
    assert(!DeviceFilter::IsSystemGenericService("ViGEmBus"));
    assert(!DeviceFilter::IsSystemGenericService("vjoy"));
    assert(!DeviceFilter::IsSystemGenericService(""));
}

void TestCrossProtocolLinkingAndSteamXInput() {
    const GUID cid = MakeTestGuid(0xAABBCCDD);
    const std::string cidStr = DeviceFilter::FormatCompactGuid(cid);

    DeviceFilterRule usageOnlyRule;
    usageOnlyRule.id = "vid_pid_045e_028e_0001_0004";
    usageOnlyRule.mode = "vid_pid";
    usageOnlyRule.vendorId = 0x045E;
    usageOnlyRule.productId = 0x028E;
    usageOnlyRule.matchUsage = true;
    usageOnlyRule.usagePage = 0x0001;
    usageOnlyRule.usage = 0x0004;
    usageOnlyRule.enabled = true;

    DeviceFilterRule steamRule;
    steamRule.id = "instance_steaminput\\type_12";
    steamRule.mode = "instance";
    steamRule.instanceId = "SteamInput\\Type_12";
    steamRule.enabled = true;

    DeviceFilterRule xinputRule;
    xinputRule.id = "instance_xinput\\user1";
    xinputRule.mode = "instance";
    xinputRule.instanceId = "XInput\\User1";
    xinputRule.enabled = true;

    const std::vector<DeviceFilterRule> rules = { usageOnlyRule, steamRule, xinputRule };
    const std::unordered_map<std::string, std::string> emptyContainers;

    // 1. matchUsage 规则不应误伤无 usage 的跨协议设备
    std::string matchedId;
    bool linked = false;
    bool propagate = false;
    assert(!DeviceFilter::MatchesCrossProtocolBlock(
        cid, 0x045E, 0x028E, nullptr, rules, emptyContainers, &matchedId, &linked, &propagate));

    // 2. 容器联动应保留真实源规则 ID（而非伪造 container_linked:<cid>）
    std::unordered_map<std::string, std::string> blockedContainers;
    blockedContainers[cidStr] = "service_vigembus";
    assert(DeviceFilter::MatchesCrossProtocolBlock(
        cid, 0x045E, 0x028E, nullptr, rules, blockedContainers, &matchedId, &linked, &propagate));
    assert(matchedId == "service_vigembus");
    assert(linked == true);
    assert(propagate == true);

    // 3. SteamInput 按类型实例规则直接命中
    DeviceTreeInfo steamTree;
    steamTree.devicePath = "SteamInput\\987654321";
    steamTree.instanceId = "SteamInput\\Type_12";
    assert(DeviceFilter::MatchesCrossProtocolBlock(
        GUID_NULL, 0, 0, &steamTree, rules, emptyContainers, &matchedId, &linked, &propagate));
    assert(matchedId == steamRule.id);
    assert(linked == false);
    assert(propagate == false);

    // 4. XInput 逻辑槽位按实例规则直接命中
    DeviceTreeInfo xinputTree;
    xinputTree.devicePath = "XInput\\User1";
    xinputTree.instanceId = "XInput\\User1";
    const DeviceFilterRule* matchedX = DeviceFilter::FindMatchingRule(xinputTree, rules);
    assert(matchedX != nullptr && matchedX->id == xinputRule.id);
    assert(!DeviceFilter::ShouldPropagateRuleToContainer(*matchedX));
}

} // namespace

int main() {
    TestRuleValidationAndDeserialization();
    TestContainerPropagationPolicy();
    TestSystemGenericServiceDetection();
    TestCrossProtocolLinkingAndSteamXInput();
    std::puts("PASS device_filter");
    return 0;
}
"""


def build_and_run():
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = subprocess.check_output([
        str(vswhere), "-latest", "-products", "*",
        "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
        "-property", "installationPath",
    ], text=True).strip()
    if not installation:
        raise RuntimeError("MSVC C++ tools were not found")

    vcvars = Path(installation) / "VC/Auxiliary/Build/vcvars64.bat"
    output = subprocess.check_output(f'"{vcvars}" && set', shell=True, text=True)
    environment = os.environ.copy()
    for line in output.splitlines():
        key, separator, value = line.partition("=")
        if separator and key:
            environment[key] = value

    compiler = sorted((Path(installation) / "VC/Tools/MSVC").glob("*/bin/Hostx64/x64/cl.exe"))[-1]
    with tempfile.TemporaryDirectory(prefix="cm-device-filter-") as directory:
        source = Path(directory) / "device_filter_test.cpp"
        exe = Path(directory) / "device_filter_test.exe"
        source.write_text(HARNESS, encoding="utf-8")

        subprocess.run([
            str(compiler),
            "/nologo", "/std:c++20", "/EHsc", "/utf-8",
            "/DUNICODE", "/D_UNICODE",
            f"/I{ROOT / 'include'}",
            f"/I{ROOT / 'packages' / 'rapidjson.temprelease.1.1.0' / 'build' / 'native' / 'include'}",
            str(source),
            str(ROOT / "src" / "DeviceFilter.cpp"),
            str(ROOT / "src" / "Utils.cpp"),
            f"/Fe{exe}",
            "/link",
            "cfgmgr32.lib", "setupapi.lib", "ole32.lib", "advapi32.lib",
        ], check=True, env=environment, cwd=directory)
        subprocess.run([str(exe)], check=True, env=environment)


def main():
    build_and_run()


if __name__ == "__main__":
    main()
