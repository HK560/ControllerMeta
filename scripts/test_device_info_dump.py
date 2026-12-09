"""通用手柄设备信息打印工具（DeviceDumpDecoder）单元测试。

直接编译并运行 src/tools/handlers/device_dump/DeviceDumpDecoder.cpp，
覆盖 HID Usage 解码、USB bInterval 换算、PnP 状态码/问题码、传输总线推断、
特殊驱动检测及设备树层级构建。
"""

from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include "tools/device_dump/DeviceDumpDecoder.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

bool Contains(const std::vector<std::string>& items, const std::string& target) {
    return std::find(items.begin(), items.end(), target) != items.end();
}

void TestHidUsageDecoding() {
    assert(DeviceDump::DecodeHidUsagePage(0x0001) == "Generic Desktop");
    assert(DeviceDump::DecodeHidUsagePage(0x0009) == "Button");
    assert(DeviceDump::DecodeHidUsagePage(0xFF00) == "Vendor Defined");
    assert(DeviceDump::DecodeHidUsagePage(0xFF80) == "Vendor Defined");

    assert(DeviceDump::DecodeHidUsage(0x0001, 0x0005) == "Game Pad");
    assert(DeviceDump::DecodeHidUsage(0x0001, 0x0030) == "X");
    assert(DeviceDump::DecodeHidUsage(0x0001, 0x0039) == "Hat Switch");
    assert(DeviceDump::DecodeHidUsage(0x0002, 0x00BB) == "Throttle");
    assert(DeviceDump::DecodeHidUsage(0x0009, 1) == "Button 1");
    assert(DeviceDump::DecodeHidUsage(0x0009, 14) == "Button 14");
    assert(DeviceDump::DecodeHidUsage(0xFF00, 0x0021) == "0x0021");

    assert(DeviceDump::DecodeLinkCollectionType(0x01) == "Application");
    assert(DeviceDump::DecodeLinkCollectionType(0x00) == "Physical");
}

void TestUsbPollingAndBcd() {
    assert(DeviceDump::DecodeUsbSpeed(1) == "Full-Speed (12 Mbps)");
    assert(DeviceDump::DecodeUsbSpeed(2) == "High-Speed (480 Mbps)");
    assert(DeviceDump::DecodeUsbTransferType(0x03) == "Interrupt");

    const auto fs1000 = DeviceDump::ComputeUsbPollingInterval(1, 3, 1);
    assert(std::fabs(fs1000.intervalMs - 1.0) < 1e-6);
    assert(std::fabs(fs1000.nominalHz - 1000.0) < 1e-6);

    const auto fs250 = DeviceDump::ComputeUsbPollingInterval(1, 3, 4);
    assert(std::fabs(fs250.intervalMs - 4.0) < 1e-6);
    assert(std::fabs(fs250.nominalHz - 250.0) < 1e-6);

    const auto hs8000 = DeviceDump::ComputeUsbPollingInterval(2, 3, 1);
    assert(std::fabs(hs8000.intervalMs - 0.125) < 1e-6);
    assert(std::fabs(hs8000.nominalHz - 8000.0) < 1e-6);

    const auto hs1000 = DeviceDump::ComputeUsbPollingInterval(2, 3, 4);
    assert(std::fabs(hs1000.intervalMs - 1.0) < 1e-6);
    assert(std::fabs(hs1000.nominalHz - 1000.0) < 1e-6);

    const auto fsIso1 = DeviceDump::ComputeUsbPollingInterval(1, 1, 1);
    assert(std::fabs(fsIso1.intervalMs - 1.0) < 1e-6);
    assert(std::fabs(fsIso1.nominalHz - 1000.0) < 1e-6);

    const auto fsIso3 = DeviceDump::ComputeUsbPollingInterval(1, 1, 3);
    assert(std::fabs(fsIso3.intervalMs - 4.0) < 1e-6);
    assert(std::fabs(fsIso3.nominalHz - 250.0) < 1e-6);

    const auto bulkZero = DeviceDump::ComputeUsbPollingInterval(2, 2, 1);
    assert(bulkZero.intervalMs == 0.0 && bulkZero.nominalHz == 0.0);

    assert(DeviceDump::FormatBcdVersion(0x0200) == "2.00");
    assert(DeviceDump::FormatBcdVersion(0x0114) == "1.14");
}

void TestPnpAndApiDecoders() {
    const auto flags = DeviceDump::DecodeDevNodeStatusFlags(0x0180200Au);
    assert(Contains(flags, "DN_DRIVER_LOADED"));
    assert(Contains(flags, "DN_STARTED"));
    assert(Contains(flags, "DN_DISABLEABLE"));
    assert(Contains(flags, "DN_NT_ENUMERATOR"));

    assert(DeviceDump::DecodeCmProblemCode(0) == "OK");
    assert(DeviceDump::DecodeCmProblemCode(22) == "CM_PROB_DISABLED");
    assert(DeviceDump::DecodeCmProblemCode(52) == "CM_PROB_UNSIGNED_DRIVER");

    assert(DeviceDump::DecodeXInputSubType(1) == "Gamepad");
    const auto xiFlags = DeviceDump::DecodeXInputCapsFlags(0x0006);
    assert(Contains(xiFlags, "FFB_SUPPORTED"));
    assert(Contains(xiFlags, "WIRELESS"));
    assert(DeviceDump::DecodeXInputBatteryType(0x01) == "Wired");
    assert(DeviceDump::DecodeXInputBatteryType(0x02) == "Alkaline");
    assert(DeviceDump::DecodeXInputBatteryLevel(0x03) == "Full");

    assert(DeviceDump::DecodeDirectInputDevType(0x00010215) == "Gamepad (sub=2)");
    const auto diFlags = DeviceDump::DecodeDirectInputCapsFlags(0x00000101);
    assert(Contains(diFlags, "DIDC_ATTACHED"));
    assert(Contains(diFlags, "DIDC_FORCEFEEDBACK"));

    const auto giKinds = DeviceDump::DecodeGameInputKinds(0x00010102u);
    assert(Contains(giKinds, "ControllerAxis"));
    assert(Contains(giKinds, "Sensors"));
    assert(Contains(giKinds, "Gamepad"));

    const auto giRumble = DeviceDump::DecodeGameInputRumbleMotors(0x0F);
    assert(Contains(giRumble, "LowFrequency"));
    assert(Contains(giRumble, "HighFrequency"));
    assert(Contains(giRumble, "LeftTrigger"));
    assert(Contains(giRumble, "RightTrigger"));
}

void TestTransportAndNotableDrivers() {
    assert(DeviceDump::InferTransportType({"USB"}, {"usbccgp"}, {"USB\\VID_054C&PID_0CE6"}, "") == "USB");
    assert(DeviceDump::InferTransportType({"BTHENUM"}, {"hidbth"}, {}, "") == "Bluetooth Classic");
    assert(DeviceDump::InferTransportType({"BTHLE"}, {"bthleenum"}, {}, "") == "Bluetooth LE");
    assert(DeviceDump::InferTransportType({"ROOT"}, {"ViGEmBus"}, {}, "") == "Virtual");

    const auto notable = DeviceDump::DetectNotableDrivers({"HidUsb", "HidHide", "xinputhid", "ViGEmBus"});
    assert(notable.size() == 3);
    assert(notable[0].driver == "HidHide");
    assert(notable[1].driver == "xinputhid");
    assert(notable[2].driver == "ViGEmBus");
}

void TestBuildNodeHierarchy() {
    // 正常树结构（含大小写不敏感匹配）+ 环路保护
    std::vector<DeviceDump::FlatTreeNodeInput> nodes = {
        { "USB\\ROOT_HUB30\\1", "PCI\\VEN_8086" },
        { "USB\\VID_054C&PID_0CE6\\SN1", "usb\\root_hub30\\1" },
        { "HID\\VID_054C&PID_0CE6\\MI_03", "USB\\VID_054C&PID_0CE6\\SN1" },
        { "CYCLE\\A", "CYCLE\\B" },
        { "CYCLE\\B", "CYCLE\\A" },
    };

    const auto links = DeviceDump::BuildNodeHierarchy(nodes);
    assert(links.size() == 5);
    assert(links[0].isRoot);
    assert(links[0].childLinkIndices.size() == 1 && links[0].childLinkIndices[0] == 1);
    assert(!links[1].isRoot);
    assert(links[1].childLinkIndices.size() == 1 && links[1].childLinkIndices[0] == 2);
    assert(!links[2].isRoot && links[2].childLinkIndices.empty());
    // 环路中恰好一个节点被提升为根，另一个节点挂在其下且不存在双向边
    assert(links[3].isRoot != links[4].isRoot);
    assert(links[3].childLinkIndices.size() + links[4].childLinkIndices.size() == 1);
}

void TestBaseContainerAndBusClassification() {
    assert(DeviceDump::IsBaseComputerContainerId("{00000000-0000-0000-FFFF-FFFFFFFFFFFF}"));
    assert(DeviceDump::IsBaseComputerContainerId("0000000000000000ffffffffffffffff"));
    assert(!DeviceDump::IsBaseComputerContainerId("{11111111-2222-3333-4444-555555555555}"));
    assert(!DeviceDump::IsBaseComputerContainerId("00000000000000000000000000000000"));
    assert(!DeviceDump::IsBaseComputerContainerId(""));

    assert(!DeviceDump::IsUsableDeviceContainerId(""));
    assert(!DeviceDump::IsUsableDeviceContainerId("00000000000000000000000000000000"));
    assert(!DeviceDump::IsUsableDeviceContainerId("{00000000-0000-0000-0000-000000000000}"));
    assert(!DeviceDump::IsUsableDeviceContainerId("0000000000000000ffffffffffffffff"));
    assert(!DeviceDump::IsUsableDeviceContainerId("{00000000-0000-0000-FFFF-FFFFFFFFFFFF}"));
    assert(DeviceDump::IsUsableDeviceContainerId("a1b2c3d4e5f600010002000300040005"));
    assert(DeviceDump::IsUsableDeviceContainerId("{A1B2C3D4-E5F6-0001-0002-000300040005}"));

    assert(DeviceDump::IsSystemBusOrHubDevNode("HTREE\\ROOT\\0", "", "", "", {}, {}));
    assert(DeviceDump::IsSystemBusOrHubDevNode("USB\\ROOT_HUB30\\4&1234&0", "USB", "USBHUB3", "USB", {}, {}));
    assert(DeviceDump::IsSystemBusOrHubDevNode("USB\\VID_05E3&PID_0610\\5&1", "USB", "USBHUB3", "USB", {}, {"USB\\CLASS_09"}));
    assert(DeviceDump::IsSystemBusOrHubDevNode("PCI\\VEN_1022&DEV_15E0\\0", "PCI", "USBXHCI", "USB", {}, {}));
    assert(DeviceDump::IsSystemBusOrHubDevNode("ACPI\\PNP0A08\\0", "ACPI", "acpi", "System", {}, {}));
    assert(DeviceDump::IsSystemBusOrHubDevNode("ROOT\\SYSTEM\\0001", "ROOT", "ViGEmBus", "System", {}, {}));
    assert(DeviceDump::IsSystemBusOrHubDevNode("BTH\\MS_BTHBRB\\6&1", "BTH", "BTHPORT", "Bluetooth", {}, {}));
    assert(DeviceDump::IsSystemBusOrHubDevNode("SWD\\COMPUTER\\MFG_ASUSTEK", "SWD", "", "Computer", {}, {}));

    assert(!DeviceDump::IsSystemBusOrHubDevNode("USB\\VID_0B05&PID_1ABE\\SN1", "USB", "usbccgp", "USB", {"USB\\VID_0B05&PID_1ABE"}, {"USB\\Class_00"}));
    assert(!DeviceDump::IsSystemBusOrHubDevNode("USB\\VID_045E&PID_028E\\SN2", "USB", "xusb22", "XnaComposite", {}, {}));
    assert(!DeviceDump::IsSystemBusOrHubDevNode("USB\\VID_045E&PID_0B12\\SN3", "USB", "xboxgip", "XboxComposite", {}, {}));
    assert(!DeviceDump::IsSystemBusOrHubDevNode("HID\\VID_045E&PID_028E&IG_00\\7&1", "HID", "mshidkmdf", "HIDClass", {}, {}));
    assert(!DeviceDump::IsSystemBusOrHubDevNode("BTHLE\\DEV_AABBCCDDEEFF\\8&1", "BTHLE", "bthleenum", "Bluetooth", {}, {}));
    assert(!DeviceDump::IsSystemBusOrHubDevNode("ACPI\\ASUS0001\\2&daba3ff&0", "ACPI", "hidi2c", "HIDClass", {}, {}));
}

} // namespace

int main() {
    TestHidUsageDecoding();
    TestUsbPollingAndBcd();
    TestPnpAndApiDecoders();
    TestTransportAndNotableDrivers();
    TestBuildNodeHierarchy();
    TestBaseContainerAndBusClassification();
    std::puts("PASS device_info_dump");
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
    with tempfile.TemporaryDirectory(prefix="cm-device-dump-") as directory:
        source = Path(directory) / "device_info_dump_test.cpp"
        exe = Path(directory) / "device_info_dump_test.exe"
        source.write_text(HARNESS, encoding="utf-8")

        subprocess.run([
            str(compiler),
            "/nologo", "/std:c++20", "/EHsc", "/utf-8",
            f"/I{ROOT / 'include'}",
            str(source),
            str(ROOT / "src" / "tools" / "handlers" / "device_dump" / "DeviceDumpDecoder.cpp"),
            f"/Fe{exe}",
        ], check=True, env=environment, cwd=directory)
        subprocess.run([str(exe)], check=True, env=environment)


def main():
    build_and_run()


if __name__ == "__main__":
    main()
