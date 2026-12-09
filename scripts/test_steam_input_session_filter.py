"""Steam Input 会话配置过滤策略的 C++ 行为单元测试。

直接编译并运行 include/SteamInputSessionFilter.h，验证在 Steam 客户端关闭
Steam Input 或仅开启部分手柄类型支持时，控制器句柄过滤与放行行为是否准确。
"""

from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include "SteamInputSessionFilter.h"

#include <cassert>
#include <cstdio>
#include <cstring>

namespace {

using namespace steam_input;

void TestAllDisabledFiltersThirdPartyControllers() {
    constexpr uint16_t none = k_ESteamInputConfigurationEnableType_None;

    assert(!IsControllerEnabledInSession(k_ESteamInputType_XBox360Controller, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_XBoxOneController, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_PS3Controller, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_PS4Controller, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_PS5Controller, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_SwitchProController, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_SwitchJoyConPair, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_SwitchJoyConSingle, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_GenericGamepad, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_Unknown, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_AppleMFiController, none, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_AndroidController, none, 0));
}

void TestPerFamilyBitmaskFiltering() {
    constexpr uint16_t xboxOnly = k_ESteamInputConfigurationEnableType_Xbox;
    assert(IsControllerEnabledInSession(k_ESteamInputType_XBox360Controller, xboxOnly, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_XBoxOneController, xboxOnly, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_PS5Controller, xboxOnly, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_SwitchProController, xboxOnly, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_GenericGamepad, xboxOnly, 0));

    constexpr uint16_t psAndSwitch =
        k_ESteamInputConfigurationEnableType_Playstation |
        k_ESteamInputConfigurationEnableType_Switch;
    assert(IsControllerEnabledInSession(k_ESteamInputType_PS3Controller, psAndSwitch, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_PS4Controller, psAndSwitch, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_PS5Controller, psAndSwitch, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_SwitchProController, psAndSwitch, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_SwitchJoyConPair, psAndSwitch, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_SwitchJoyConSingle, psAndSwitch, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_XBoxOneController, psAndSwitch, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_GenericGamepad, psAndSwitch, 0));

    constexpr uint16_t genericOnly = k_ESteamInputConfigurationEnableType_Generic;
    assert(IsControllerEnabledInSession(k_ESteamInputType_GenericGamepad, genericOnly, 0));
    assert(!IsControllerEnabledInSession(k_ESteamInputType_XBoxOneController, genericOnly, 0));
}

void TestValveNativeHardwareAlwaysAllowed() {
    constexpr uint16_t none = k_ESteamInputConfigurationEnableType_None;

    assert(IsSteamInputNativeHardware(k_ESteamInputType_SteamController));
    assert(IsSteamInputNativeHardware(k_ESteamInputType_SteamDeckController));
    assert(IsSteamInputNativeHardware(k_ESteamInputType_MobileTouch));
    assert(!IsSteamInputNativeHardware(k_ESteamInputType_XBoxOneController));

    assert(IsControllerEnabledInSession(k_ESteamInputType_SteamController, none, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_SteamDeckController, none, 0));
    assert(IsControllerEnabledInSession(k_ESteamInputType_MobileTouch, none, 0));
}

void TestRemotePlayAlwaysAllowed() {
    constexpr uint16_t none = k_ESteamInputConfigurationEnableType_None;

    assert(IsControllerEnabledInSession(k_ESteamInputType_XBoxOneController, none, 42));
    assert(IsControllerEnabledInSession(k_ESteamInputType_PS5Controller, none, 1));
    assert(IsControllerEnabledInSession(k_ESteamInputType_GenericGamepad, none, 999));
    assert(IsControllerEnabledInSession(k_ESteamInputType_Unknown, none, 7));
}

void TestTypeNamesAndMasks() {
    assert(std::strcmp(SteamInputTypeName(k_ESteamInputType_XBoxOneController), "Xbox One / Series") == 0);
    assert(std::strcmp(SteamInputTypeName(k_ESteamInputType_PS5Controller), "PlayStation 5") == 0);
    assert(std::strcmp(SteamInputTypeName(k_ESteamInputType_SteamDeckController), "Steam Deck") == 0);
    assert(std::strcmp(SteamInputTypeName(k_ESteamInputType_Unknown), "Unknown") == 0);

    assert(RequiredSessionConfigMask(k_ESteamInputType_XBoxOneController) == k_ESteamInputConfigurationEnableType_Xbox);
    assert(RequiredSessionConfigMask(k_ESteamInputType_PS5Controller) == k_ESteamInputConfigurationEnableType_Playstation);
    assert(RequiredSessionConfigMask(k_ESteamInputType_SwitchProController) == k_ESteamInputConfigurationEnableType_Switch);
    assert(RequiredSessionConfigMask(k_ESteamInputType_GenericGamepad) == k_ESteamInputConfigurationEnableType_Generic);
    assert(RequiredSessionConfigMask(k_ESteamInputType_SteamDeckController) == k_ESteamInputConfigurationEnableType_None);
}

} // namespace

int main() {
    TestAllDisabledFiltersThirdPartyControllers();
    TestPerFamilyBitmaskFiltering();
    TestValveNativeHardwareAlwaysAllowed();
    TestRemotePlayAlwaysAllowed();
    TestTypeNamesAndMasks();
    std::puts("PASS steam_input_session_filter");
    return 0;
}
"""


def build_and_run():
    steam_header = ROOT / "src" / "public" / "steam" / "isteaminput.h"
    if not steam_header.exists():
        print("SKIP steam_input_session_filter (Steamworks SDK headers not present under src/public/steam/)")
        return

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
    with tempfile.TemporaryDirectory(prefix="cm-steam-filter-") as directory:
        source = Path(directory) / "steam_input_session_filter_test.cpp"
        exe = Path(directory) / "steam_input_session_filter_test.exe"
        source.write_text(HARNESS, encoding="utf-8")

        subprocess.run([
            str(compiler),
            "/nologo", "/std:c++20", "/EHsc", "/utf-8",
            f"/I{ROOT / 'include'}",
            f"/I{ROOT / 'src' / 'public' / 'steam'}",
            str(source),
            f"/Fe{exe}",
        ], check=True, env=environment, cwd=directory)
        subprocess.run([str(exe)], check=True, env=environment)


def main():
    build_and_run()


if __name__ == "__main__":
    main()
