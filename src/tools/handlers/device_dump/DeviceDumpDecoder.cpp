#include "tools/device_dump/DeviceDumpDecoder.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <unordered_map>
#include <unordered_set>

namespace DeviceDump {
namespace {

std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string ToUpperAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return s;
}

std::string NormalizeContainerIdHex(const std::string& containerId) {
    std::string hex;
    hex.reserve(containerId.size());
    for (unsigned char ch : containerId) {
        if (ch == '{' || ch == '}' || ch == '-' || std::isspace(ch)) {
            continue;
        }
        hex.push_back(static_cast<char>(std::tolower(ch)));
    }
    return hex;
}

bool ContainsIgnoreCase(const std::string& haystack, const char* needle) {
    if (haystack.empty() || !needle || needle[0] == '\0') {
        return false;
    }
    return ToLowerAscii(haystack).find(ToLowerAscii(needle)) != std::string::npos;
}

std::string FormatHexU16(uint16_t val) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%04X", static_cast<unsigned>(val));
    return std::string(buf);
}

std::string FormatHexU32(uint32_t val) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned>(val));
    return std::string(buf);
}

} // namespace

std::string DecodeHidUsagePage(uint16_t usagePage) {
    switch (usagePage) {
    case 0x0001: return "Generic Desktop";
    case 0x0002: return "Simulation Controls";
    case 0x0003: return "VR Controls";
    case 0x0004: return "Sport Controls";
    case 0x0005: return "Game Controls";
    case 0x0006: return "Generic Device Controls";
    case 0x0007: return "Keyboard/Keypad";
    case 0x0008: return "LED";
    case 0x0009: return "Button";
    case 0x000A: return "Ordinal";
    case 0x000B: return "Telephony";
    case 0x000C: return "Consumer";
    case 0x000D: return "Digitizers";
    case 0x000E: return "Haptics";
    case 0x000F: return "PID (Physical Interface Device)";
    case 0x0010: return "Unicode";
    case 0x0014: return "Alphanumeric Display";
    case 0x0020: return "Sensors";
    case 0x0040: return "Medical Instrument";
    case 0x0080: return "Monitor";
    case 0x0084: return "Power Device";
    case 0x0085: return "Battery System";
    default:
        if (usagePage >= 0xFF00) {
            return "Vendor Defined";
        }
        return "Page " + FormatHexU16(usagePage);
    }
}

std::string DecodeHidUsage(uint16_t usagePage, uint16_t usage) {
    switch (usagePage) {
    case 0x0001: // Generic Desktop
        switch (usage) {
        case 0x0001: return "Pointer";
        case 0x0002: return "Mouse";
        case 0x0004: return "Joystick";
        case 0x0005: return "Game Pad";
        case 0x0006: return "Keyboard";
        case 0x0007: return "Keypad";
        case 0x0008: return "Multi-axis Controller";
        case 0x0030: return "X";
        case 0x0031: return "Y";
        case 0x0032: return "Z";
        case 0x0033: return "Rx";
        case 0x0034: return "Ry";
        case 0x0035: return "Rz";
        case 0x0036: return "Slider";
        case 0x0037: return "Dial";
        case 0x0038: return "Wheel";
        case 0x0039: return "Hat Switch";
        case 0x003A: return "Counted Buffer";
        case 0x003B: return "Byte Count";
        case 0x003C: return "Motion Wakeup";
        case 0x003D: return "Start";
        case 0x003E: return "Select";
        case 0x0040: return "Vx";
        case 0x0041: return "Vy";
        case 0x0042: return "Vz";
        case 0x0043: return "Vbrx";
        case 0x0044: return "Vbry";
        case 0x0045: return "Vbrz";
        case 0x0046: return "Vno";
        case 0x0080: return "System Control";
        case 0x0090: return "D-Pad Up";
        case 0x0091: return "D-Pad Down";
        case 0x0092: return "D-Pad Right";
        case 0x0093: return "D-Pad Left";
        default: break;
        }
        break;
    case 0x0002: // Simulation Controls
        switch (usage) {
        case 0x00BA: return "Rudder";
        case 0x00BB: return "Throttle";
        case 0x00C4: return "Accelerator";
        case 0x00C5: return "Brake";
        case 0x00C6: return "Clutch";
        case 0x00C7: return "Shifter";
        case 0x00C8: return "Steering";
        default: break;
        }
        break;
    case 0x0005: // Game Controls
        switch (usage) {
        case 0x0001: return "3D Game Controller";
        case 0x0002: return "Pinball Device";
        case 0x0003: return "Gun Device";
        case 0x0020: return "Point of View";
        case 0x0021: return "Turn Right/Left";
        case 0x0022: return "Pitch Forward/Backward";
        case 0x0023: return "Roll Right/Left";
        case 0x0024: return "Move Right/Left";
        case 0x0025: return "Move Forward/Backward";
        case 0x0026: return "Move Up/Down";
        case 0x0037: return "Gamepad Fire/Jump";
        case 0x0039: return "Gamepad Trigger";
        default: break;
        }
        break;
    case 0x0006: // Generic Device Controls
        switch (usage) {
        case 0x0020: return "Battery Strength";
        case 0x0021: return "Wireless Channel";
        case 0x0022: return "Wireless ID";
        default: break;
        }
        break;
    case 0x0009: // Button
        if (usage == 0) {
            return "No Button";
        }
        return "Button " + std::to_string(usage);
    case 0x000C: // Consumer
        switch (usage) {
        case 0x0001: return "Consumer Control";
        case 0x00B2: return "Record";
        case 0x0221: return "AC Search";
        case 0x0223: return "AC Home";
        case 0x0224: return "AC Back";
        default: break;
        }
        break;
    case 0x000E: // Haptics
        switch (usage) {
        case 0x0001: return "Simple Haptic Controller";
        case 0x0020: return "Waveform List";
        case 0x0021: return "Duration List";
        case 0x0022: return "Auto Trigger";
        case 0x0023: return "Manual Trigger";
        case 0x0024: return "Intensity";
        default: break;
        }
        break;
    case 0x000F: // Physical Interface Device
        switch (usage) {
        case 0x0001: return "Physical Interface Device";
        case 0x0021: return "Set Effect Report";
        case 0x0050: return "Effect Parameter Block";
        case 0x0077: return "Effect Operation";
        case 0x0092: return "PID State Report";
        case 0x0095: return "Device Control Report";
        case 0x0097: return "Device Gain Report";
        default: break;
        }
        break;
    default:
        break;
    }

    return FormatHexU16(usage);
}

std::string DecodeLinkCollectionType(uint8_t collectionType) {
    switch (collectionType) {
    case 0x00: return "Physical";
    case 0x01: return "Application";
    case 0x02: return "Logical";
    case 0x03: return "Report";
    case 0x04: return "Named Array";
    case 0x05: return "Usage Switch";
    case 0x06: return "Usage Modifier";
    default: {
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), "0x%02X", static_cast<unsigned>(collectionType));
        return std::string(buf);
    }
    }
}

std::vector<std::string> DecodeDevNodeStatusFlags(uint32_t status) {
    struct FlagDef {
        uint32_t bit;
        const char* name;
    };
    // 标准 Windows cfgmgr32 DN_* 标志位
    static constexpr FlagDef kFlags[] = {
        { 0x00000001u, "DN_ROOT_ENUMERATED" },
        { 0x00000002u, "DN_DRIVER_LOADED" },
        { 0x00000004u, "DN_ENUM_LOADED" },
        { 0x00000008u, "DN_STARTED" },
        { 0x00000010u, "DN_MANUAL" },
        { 0x00000020u, "DN_NEED_TO_ENUM" },
        { 0x00000040u, "DN_NOT_FIRST_TIME" },
        { 0x00000080u, "DN_HARDWARE_ENUM" },
        { 0x00000400u, "DN_HAS_PROBLEM" },
        { 0x00000800u, "DN_FILTERED" },
        { 0x00001000u, "DN_MOVED" },
        { 0x00002000u, "DN_DISABLEABLE" },
        { 0x00004000u, "DN_REMOVABLE" },
        { 0x00008000u, "DN_PRIVATE_PROBLEM" },
        { 0x00020000u, "DN_NO_SHOW_IN_DM" },
        { 0x00080000u, "DN_WILL_BE_REMOVED" },
        { 0x01000000u, "DN_NT_ENUMERATOR" },
        { 0x02000000u, "DN_NT_DRIVER" },
        { 0x04000000u, "DN_NEEDS_LOCKING" },
        { 0x20000000u, "DN_NEED_RESTART" },
    };

    std::vector<std::string> out;
    for (const auto& f : kFlags) {
        if ((status & f.bit) != 0) {
            out.emplace_back(f.name);
        }
    }
    return out;
}

std::string DecodeCmProblemCode(uint32_t problemCode) {
    switch (problemCode) {
    case 0: return "OK";
    case 1: return "CM_PROB_NOT_CONFIGURED";
    case 3: return "CM_PROB_OUT_OF_MEMORY";
    case 10: return "CM_PROB_FAILED_START";
    case 12: return "CM_PROB_NORMAL_CONFLICT";
    case 14: return "CM_PROB_NEED_RESTART";
    case 18: return "CM_PROB_REINSTALL";
    case 19: return "CM_PROB_REGISTRY";
    case 21: return "CM_PROB_WILL_BE_REMOVED";
    case 22: return "CM_PROB_DISABLED";
    case 24: return "CM_PROB_DEVICE_NOT_THERE";
    case 28: return "CM_PROB_FAILED_INSTALL";
    case 31: return "CM_PROB_FAILED_ADD";
    case 32: return "CM_PROB_DISABLED_SERVICE";
    case 33: return "CM_PROB_TRANSLATION_FAILED";
    case 34: return "CM_PROB_NO_SOFTCONFIG";
    case 37: return "CM_PROB_FAILED_DRIVER_ENTRY";
    case 38: return "CM_PROB_DRIVER_FAILED_PRIOR_UNLOAD";
    case 39: return "CM_PROB_DRIVER_FAILED_LOAD";
    case 40: return "CM_PROB_DRIVER_SERVICE_KEY_INVALID";
    case 41: return "CM_PROB_LEGACY_SERVICE_NO_DEVICES";
    case 42: return "CM_PROB_DUPLICATE_DEVICE";
    case 43: return "CM_PROB_FAILED_POST_START";
    case 44: return "CM_PROB_HALTED";
    case 45: return "CM_PROB_PHANTOM";
    case 47: return "CM_PROB_HELD_FOR_EJECT";
    case 48: return "CM_PROB_DRIVER_BLOCKED";
    case 49: return "CM_PROB_REGISTRY_TOO_LARGE";
    case 50: return "CM_PROB_SETPROPERTIES_FAILED";
    case 51: return "CM_PROB_WAITING_ON_DEPENDENCY";
    case 52: return "CM_PROB_UNSIGNED_DRIVER";
    case 53: return "CM_PROB_USED_BY_DEBUGGER";
    case 54: return "CM_PROB_DEVICE_RESET";
    default: return "CM_PROB_" + std::to_string(problemCode);
    }
}

std::string DecodeUsbSpeed(uint8_t speed) {
    switch (speed) {
    case 0: return "Low-Speed (1.5 Mbps)";
    case 1: return "Full-Speed (12 Mbps)";
    case 2: return "High-Speed (480 Mbps)";
    case 3: return "SuperSpeed (5+ Gbps)";
    default: return "Unknown (" + std::to_string(speed) + ")";
    }
}

std::string DecodeUsbTransferType(uint8_t bmAttributes) {
    switch (bmAttributes & 0x03u) {
    case 0: return "Control";
    case 1: return "Isochronous";
    case 2: return "Bulk";
    case 3: return "Interrupt";
    default: return "Unknown";
    }
}

UsbPollingEstimate ComputeUsbPollingInterval(uint8_t usbSpeed, uint8_t transferType, uint8_t bInterval) {
    UsbPollingEstimate est;
    const uint8_t maskedType = transferType & 0x03u;
    if (bInterval == 0 || (maskedType != 3 && maskedType != 1)) {
        return est;
    }

    // USB 2.0 规范：
    // - Low/Full Speed 中断端点：bInterval 直接表示 1ms 帧数
    // - Low/Full Speed 等时端点：2^(bInterval-1) * 1ms 帧
    // - High/Super Speed 中断与等时端点：2^(bInterval-1) * 0.125ms 微帧
    if (usbSpeed <= 1) {
        if (maskedType == 3) {
            est.intervalMs = static_cast<double>(bInterval);
        } else {
            const int exp = std::clamp<int>(static_cast<int>(bInterval), 1, 16) - 1;
            est.intervalMs = static_cast<double>(1u << exp);
        }
    } else {
        const int exp = std::clamp<int>(static_cast<int>(bInterval), 1, 16) - 1;
        est.intervalMs = 0.125 * static_cast<double>(1u << exp);
    }

    if (est.intervalMs > 0.0) {
        est.nominalHz = 1000.0 / est.intervalMs;
    }
    return est;
}

std::string FormatBcdVersion(uint16_t bcd) {
    const unsigned major = ((bcd >> 12) & 0x0Fu) * 10u + ((bcd >> 8) & 0x0Fu);
    const unsigned minor = ((bcd >> 4) & 0x0Fu) * 10u + (bcd & 0x0Fu);
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%u.%02u", major, minor);
    return std::string(buf);
}

std::string DecodeXInputSubType(uint8_t subType) {
    switch (subType) {
    case 0x00: return "Unknown";
    case 0x01: return "Gamepad";
    case 0x02: return "Wheel";
    case 0x03: return "Arcade Stick";
    case 0x04: return "Flight Stick";
    case 0x05: return "Dance Pad";
    case 0x06: return "Guitar";
    case 0x07: return "Guitar Alternate";
    case 0x08: return "Drum Kit";
    case 0x0B: return "Guitar Bass";
    case 0x13: return "Arcade Pad";
    default: return "SubType " + std::to_string(subType);
    }
}

std::vector<std::string> DecodeXInputCapsFlags(uint16_t flags) {
    std::vector<std::string> out;
    if (flags & 0x0001u) out.emplace_back("VOICE_SUPPORTED");
    if (flags & 0x0002u) out.emplace_back("FFB_SUPPORTED");
    if (flags & 0x0004u) out.emplace_back("WIRELESS");
    if (flags & 0x0008u) out.emplace_back("PMD_SUPPORTED");
    if (flags & 0x0010u) out.emplace_back("NO_NAVIGATION");
    return out;
}

std::string DecodeXInputBatteryType(uint8_t batteryType) {
    switch (batteryType) {
    case 0x00: return "Disconnected";
    case 0x01: return "Wired";
    case 0x02: return "Alkaline";
    case 0x03: return "NiMH";
    case 0xFF: return "Unknown";
    default: return "Type " + std::to_string(batteryType);
    }
}

std::string DecodeXInputBatteryLevel(uint8_t batteryLevel) {
    switch (batteryLevel) {
    case 0x00: return "Empty";
    case 0x01: return "Low";
    case 0x02: return "Medium";
    case 0x03: return "Full";
    default: return "Level " + std::to_string(batteryLevel);
    }
}

std::string DecodeDirectInputDevType(uint32_t dwDevType) {
    const uint32_t primary = dwDevType & 0xFFu;
    const uint32_t sub = (dwDevType >> 8) & 0xFFu;
    switch (primary) {
    case 0x14: return "Joystick (sub=" + std::to_string(sub) + ")";
    case 0x15: return "Gamepad (sub=" + std::to_string(sub) + ")";
    case 0x16: return "Driving (sub=" + std::to_string(sub) + ")";
    case 0x17: return "Flight (sub=" + std::to_string(sub) + ")";
    case 0x18: return "1stPerson (sub=" + std::to_string(sub) + ")";
    case 0x19: return "DeviceCtrl (sub=" + std::to_string(sub) + ")";
    case 0x1A: return "ScreenPointer (sub=" + std::to_string(sub) + ")";
    case 0x1B: return "Remote (sub=" + std::to_string(sub) + ")";
    case 0x1C: return "Supplemental (sub=" + std::to_string(sub) + ")";
    default: return "DevType " + FormatHexU32(dwDevType);
    }
}

std::vector<std::string> DecodeDirectInputCapsFlags(uint32_t dwFlags) {
    struct FlagDef {
        uint32_t bit;
        const char* name;
    };
    static constexpr FlagDef kFlags[] = {
        { 0x00000001u, "DIDC_ATTACHED" },
        { 0x00000002u, "DIDC_POLLEDDEVICE" },
        { 0x00000004u, "DIDC_EMULATED" },
        { 0x00000008u, "DIDC_POLLEDDATAFORMAT" },
        { 0x00000100u, "DIDC_FORCEFEEDBACK" },
        { 0x00000200u, "DIDC_FFATTACK" },
        { 0x00000400u, "DIDC_FFFADE" },
        { 0x00000800u, "DIDC_SATURATION" },
        { 0x00001000u, "DIDC_POSNEGCOEFFICIENTS" },
        { 0x00002000u, "DIDC_POSNEGSATURATION" },
        { 0x00004000u, "DIDC_DEADBAND" },
        { 0x00008000u, "DIDC_STARTDELAY" },
        { 0x00010000u, "DIDC_ALIAS" },
        { 0x00020000u, "DIDC_PHANTOM" },
        { 0x00040000u, "DIDC_HIDDEN" },
    };

    std::vector<std::string> out;
    for (const auto& f : kFlags) {
        if ((dwFlags & f.bit) != 0) {
            out.emplace_back(f.name);
        }
    }
    return out;
}

std::vector<std::string> DecodeGameInputKinds(uint32_t kinds) {
    struct FlagDef {
        uint32_t bit;
        const char* name;
    };
    // 对齐 Microsoft.GameInput v3 GameInputKind 枚举位掩码
    static constexpr FlagDef kKinds[] = {
        { 0x00000001u, "RawDeviceReport" },
        { 0x00000002u, "ControllerAxis" },
        { 0x00000004u, "ControllerButton" },
        { 0x00000008u, "ControllerSwitch" },
        { 0x00000010u, "Keyboard" },
        { 0x00000020u, "Mouse" },
        { 0x00000100u, "Sensors" },
        { 0x00000200u, "Touch" },
        { 0x00010000u, "Gamepad" },
        { 0x00020000u, "RacingWheel" },
        { 0x00040000u, "ArcadeStick" },
        { 0x00080000u, "FlightStick" },
        { 0x00100000u, "UiNavigation" },
    };

    std::vector<std::string> out;
    for (const auto& k : kKinds) {
        if ((kinds & k.bit) != 0) {
            out.emplace_back(k.name);
        }
    }
    return out;
}

std::vector<std::string> DecodeGameInputRumbleMotors(uint32_t motors) {
    std::vector<std::string> out;
    if (motors & 0x01u) out.emplace_back("LowFrequency");
    if (motors & 0x02u) out.emplace_back("HighFrequency");
    if (motors & 0x04u) out.emplace_back("LeftTrigger");
    if (motors & 0x08u) out.emplace_back("RightTrigger");
    return out;
}

std::string InferTransportType(
    const std::vector<std::string>& enumerators,
    const std::vector<std::string>& services,
    const std::vector<std::string>& hardwareIds,
    const std::string& devicePath) {
    auto anyMatch = [](const std::vector<std::string>& items, const char* needle) {
        for (const auto& item : items) {
            if (ContainsIgnoreCase(item, needle)) {
                return true;
            }
        }
        return false;
    };

    if (anyMatch(enumerators, "BTHLE") ||
        anyMatch(services, "bthleenum") ||
        anyMatch(hardwareIds, "BTHLE\\") ||
        anyMatch(hardwareIds, "BTHLEDEVICE") ||
        ContainsIgnoreCase(devicePath, "BTHLE")) {
        return "Bluetooth LE";
    }

    if (anyMatch(enumerators, "BTHENUM") ||
        anyMatch(services, "hidbth") ||
        anyMatch(services, "bthusb") ||
        anyMatch(hardwareIds, "BTHENUM\\") ||
        anyMatch(hardwareIds, "{00001124-0000-1000-8000-00805f9b34fb}") ||
        ContainsIgnoreCase(devicePath, "BTHENUM")) {
        return "Bluetooth Classic";
    }

    if (anyMatch(services, "vigembus") ||
        anyMatch(services, "vjoy") ||
        anyMatch(services, "scpvbus") ||
        anyMatch(services, "ds3bus") ||
        anyMatch(hardwareIds, "VIGEM\\") ||
        anyMatch(hardwareIds, "Nefarius")) {
        return "Virtual";
    }

    if (anyMatch(enumerators, "USB") ||
        anyMatch(services, "hidusb") ||
        anyMatch(services, "usbccgp") ||
        anyMatch(services, "xusb") ||
        anyMatch(services, "xboxgip") ||
        anyMatch(services, "winusb") ||
        anyMatch(hardwareIds, "USB\\") ||
        ContainsIgnoreCase(devicePath, "USB#")) {
        return "USB";
    }

    if (anyMatch(enumerators, "ROOT") || anyMatch(enumerators, "SWD")) {
        return "Virtual";
    }

    return "Unknown";
}

std::vector<NotableDriverMatch> DetectNotableDrivers(const std::vector<std::string>& servicesAndFilters) {
    struct DriverPattern {
        const char* exactOrPrefix;
        bool prefix;
        const char* canonicalName;
        const char* category;
        const char* note;
    };

    static constexpr DriverPattern kPatterns[] = {
        { "vigembus", false, "ViGEmBus", "virtual_bus", "Virtual gamepad emulation bus (Xbox 360 / DS4)" },
        { "hidhide", false, "HidHide", "filter", "HID device hiding / cloaking filter driver" },
        { "xinputhid", false, "xinputhid", "filter", "XInput-over-HID filter driver" },
        { "vjoy", false, "vJoy", "virtual_bus", "Virtual joystick driver" },
        { "scpvbus", false, "ScpVBus", "virtual_bus", "Legacy SCP virtual bus driver" },
        { "ds3bus", false, "Ds3Bus", "virtual_bus", "DS3 virtual bus driver" },
        { "rewasd", true, "reWASD", "filter", "reWASD remapper virtual/filter driver" },
        { "winusb", false, "WinUSB", "custom_usb", "Generic user-mode USB driver (custom / DFU)" },
        { "libusbk", false, "libusbK", "custom_usb", "libusbK custom USB driver" },
        { "libusb0", false, "libusb0", "custom_usb", "libusb-win32 custom USB driver" },
        { "xboxgip", false, "xboxgip", "xinput_stack", "Xbox Gaming Input Protocol driver" },
        { "xboxgipsrv", false, "xboxgipsrv", "xinput_stack", "Xbox GIP service driver" },
        { "xusb", true, "xusb", "xinput_stack", "Xbox 360 XUSB driver" },
        { "usbccgp", false, "usbccgp", "composite", "USB Composite Parent driver" },
        { "hidbth", false, "hidbth", "bluetooth_stack", "Bluetooth HID minidriver" },
        { "bthleenum", false, "bthleenum", "bluetooth_stack", "Bluetooth Low Energy GATT enumerator" },
    };

    std::vector<NotableDriverMatch> matches;
    std::unordered_set<std::string> seen;

    for (const auto& item : servicesAndFilters) {
        if (item.empty()) {
            continue;
        }
        const std::string lower = ToLowerAscii(item);
        for (const auto& p : kPatterns) {
            const bool matched = p.prefix
                ? (lower.rfind(p.exactOrPrefix, 0) == 0)
                : (lower == p.exactOrPrefix);
            if (matched && seen.insert(p.canonicalName).second) {
                matches.push_back(NotableDriverMatch{
                    p.canonicalName,
                    p.category,
                    p.note,
                });
            }
        }
    }
    return matches;
}

std::vector<TreeNodeLink> BuildNodeHierarchy(const std::vector<FlatTreeNodeInput>& nodes) {
    std::vector<TreeNodeLink> links(nodes.size());
    std::unordered_map<std::string, size_t> indexById;
    indexById.reserve(nodes.size());

    for (size_t i = 0; i < nodes.size(); ++i) {
        links[i].inputIndex = i;
        if (!nodes[i].instanceId.empty()) {
            indexById.emplace(ToUpperAscii(nodes[i].instanceId), i);
        }
    }

    std::vector<size_t> parentOf(nodes.size(), static_cast<size_t>(-1));
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].parentInstanceId.empty()) {
            links[i].isRoot = true;
            continue;
        }
        const auto it = indexById.find(ToUpperAscii(nodes[i].parentInstanceId));
        if (it == indexById.end() || it->second == i) {
            links[i].isRoot = true;
            continue;
        }

        // 检查从候选父节点向上是否会回环到 i，防止异常 PnP 数据导致死循环
        bool createsCycle = false;
        size_t cursor = it->second;
        std::unordered_set<size_t> visited;
        while (cursor != static_cast<size_t>(-1)) {
            if (cursor == i || !visited.insert(cursor).second) {
                createsCycle = true;
                break;
            }
            cursor = parentOf[cursor];
        }

        if (createsCycle) {
            links[i].isRoot = true;
        } else {
            parentOf[i] = it->second;
            links[it->second].childLinkIndices.push_back(i);
        }
    }

    return links;
}

bool IsBaseComputerContainerId(const std::string& containerId) {
    return NormalizeContainerIdHex(containerId) == "0000000000000000ffffffffffffffff";
}

bool IsUsableDeviceContainerId(const std::string& containerId) {
    const std::string hex = NormalizeContainerIdHex(containerId);
    if (hex.empty()) {
        return false;
    }
    if (hex == "00000000000000000000000000000000") {
        return false;
    }
    if (hex == "0000000000000000ffffffffffffffff") {
        return false;
    }
    return true;
}

bool IsSystemBusOrHubDevNode(
    const std::string& instanceId,
    const std::string& enumerator,
    const std::string& service,
    const std::string& className,
    const std::vector<std::string>& hardwareIds,
    const std::vector<std::string>& compatibleIds) {
    const std::string upperId = ToUpperAscii(instanceId);
    const std::string upperEnum = ToUpperAscii(enumerator);
    const std::string lowerSvc = ToLowerAscii(service);
    const std::string lowerClass = ToLowerAscii(className);

    static constexpr const char* kSystemInstancePrefixes[] = {
        "HTREE\\ROOT\\",
        "ROOT\\",
        "PCI\\",
        "ACPI_HAL\\",
        "SWD\\",
        "SCSI\\",
        "STORAGE\\",
        "USB\\ROOT_HUB",
        "USB4\\ROOT_",
        "BTH\\MS_BTH",
    };
    for (const char* prefix : kSystemInstancePrefixes) {
        if (upperId.rfind(prefix, 0) == 0) {
            return true;
        }
    }

    static constexpr const char* kSystemEnumerators[] = {
        "HTREE",
        "ROOT",
        "PCI",
        "ACPI_HAL",
        "SWD",
        "BTH",
    };
    for (const char* sysEnum : kSystemEnumerators) {
        if (upperEnum == sysEnum) {
            return true;
        }
    }

    if (upperEnum == "ACPI") {
        const bool isAcpiHidController =
            lowerSvc == "hidi2c" ||
            lowerSvc == "hidspi" ||
            lowerSvc == "mshidkmdf" ||
            lowerSvc == "hidclass" ||
            lowerSvc == "hidusb";
        if (!isAcpiHidController) {
            return true;
        }
    }

    if (lowerClass == "computer") {
        return true;
    }

    static constexpr const char* kBusOrHubServices[] = {
        "usbhub",
        "usbhub3",
        "usbhub20",
        "genericusbhub",
        "usbxhci",
        "usbehci",
        "usbohci",
        "usbuhci",
        "usb4hostrouter",
        "usb4devicerouter",
        "ucx01000",
        "pci",
        "acpi",
        "bthport",
        "bthusb",
        "bthmini",
    };
    for (const char* svc : kBusOrHubServices) {
        if (lowerSvc == svc) {
            return true;
        }
    }

    static constexpr const char* kHubIdTokens[] = {
        "USB\\CLASS_09",
        "USB\\USB20_HUB",
        "USB\\USB30_HUB",
        "USB\\ROOT_HUB",
    };
    auto containsHubToken = [](const std::vector<std::string>& ids) {
        for (const auto& id : ids) {
            const std::string upper = ToUpperAscii(id);
            for (const char* token : kHubIdTokens) {
                if (upper.find(token) != std::string::npos) {
                    return true;
                }
            }
        }
        return false;
    };
    if (containsHubToken(hardwareIds) || containsHubToken(compatibleIds)) {
        return true;
    }

    return false;
}

} // namespace DeviceDump
