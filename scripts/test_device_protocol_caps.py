"""设备底层驱动协议分类的单元测试。

直接编译并运行 src/DeviceFilter.cpp 中的 ClassifyDriverNodeProtocols，
覆盖主服务（Service）与过滤驱动（UpperFilters/LowerFilters）识别（如 xinputhid）。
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

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

bool g_highResTimerActive = false;

namespace {

bool ContainsToken(const std::vector<std::string>& items, const char* target) {
    return std::find(items.begin(), items.end(), target) != items.end();
}

void TestUpperFilterXInputHid() {
    std::vector<std::string> protocols;
    DeviceFilter::ClassifyDriverNodeProtocols(
        "HidUsb",
        "HIDClass",
        {},
        {},
        protocols,
        {"xinputhid"});

    assert(ContainsToken(protocols, "hid"));
    assert(ContainsToken(protocols, "xinputhid"));
    assert(protocols.size() == 2);
}

void TestDirectServiceXInputHid() {
    std::vector<std::string> protocols;
    DeviceFilter::ClassifyDriverNodeProtocols(
        "xinputhid",
        "HIDClass",
        {},
        {},
        protocols);

    assert(ContainsToken(protocols, "xinputhid"));
    assert(ContainsToken(protocols, "hid"));
}

void TestLowerFilterAndCaseInsensitive() {
    std::vector<std::string> protocols;
    DeviceFilter::ClassifyDriverNodeProtocols(
        "HidUsb",
        "HIDClass",
        {},
        {},
        protocols,
        {"WinUSB", "XInputHid"});

    assert(ContainsToken(protocols, "hid"));
    assert(ContainsToken(protocols, "winusb"));
    assert(ContainsToken(protocols, "xinputhid"));
}

void TestXusbPrefixAndDeduplication() {
    std::vector<std::string> protocols;
    DeviceFilter::ClassifyDriverNodeProtocols(
        "xusb22",
        "XnaComposite",
        {},
        {},
        protocols,
        {"xusb21"});

    assert(ContainsToken(protocols, "xusb"));
    assert(protocols.size() == 1);
}

void TestPlainHidHasNoXInputHid() {
    std::vector<std::string> protocols;
    DeviceFilter::ClassifyDriverNodeProtocols(
        "HidUsb",
        "HIDClass",
        {},
        {},
        protocols);

    assert(ContainsToken(protocols, "hid"));
    assert(!ContainsToken(protocols, "xinputhid"));
    assert(protocols.size() == 1);
}

} // namespace

int main() {
    TestUpperFilterXInputHid();
    TestDirectServiceXInputHid();
    TestLowerFilterAndCaseInsensitive();
    TestXusbPrefixAndDeduplication();
    TestPlainHidHasNoXInputHid();
    std::puts("PASS device_protocol_caps");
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
    with tempfile.TemporaryDirectory(prefix="cm-proto-caps-") as directory:
        source = Path(directory) / "device_protocol_caps_test.cpp"
        exe = Path(directory) / "device_protocol_caps_test.exe"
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
