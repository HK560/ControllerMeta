#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <Windows.h>
#include <dinput.h>
#include <devioctl.h>
#include <usbioctl.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <SetupAPI.h>
#include <cfgmgr32.h>
#include <devpkey.h>
#include <objbase.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <queue>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Utils.h"
#include "tools/device_dump/DeviceDumpCollectors.h"

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "cfgmgr32.lib")
#pragma comment(lib, "hid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "version.lib")

namespace DeviceDump {
namespace {

// 不包含 <initguid.h>，本地定义所需 GUID，避免与 GamepadHID.cpp 链接冲突
constexpr GUID kGuidDevInterfaceHid = {
    0x4D1E55B2L, 0xF16F, 0x11CF, { 0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30 }
};

constexpr GUID kGuidDevInterfaceUsbHub = {
    0xF18A0E88L, 0xC30C, 0x11D0, { 0x88, 0x15, 0x00, 0xA0, 0xC9, 0x06, 0xBE, 0xD8 }
};

constexpr GUID kIidDirectInput8W = {
    0xBF798031L, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 }
};

struct XInputGamepadRaw {
    WORD wButtons;
    BYTE bLeftTrigger;
    BYTE bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
};

struct XInputStateRaw {
    DWORD dwPacketNumber;
    XInputGamepadRaw Gamepad;
};

struct XInputVibrationRaw {
    WORD wLeftMotorSpeed;
    WORD wRightMotorSpeed;
};

struct XInputCapabilitiesRaw {
    BYTE Type;
    BYTE SubType;
    WORD Flags;
    XInputGamepadRaw Gamepad;
    XInputVibrationRaw Vibration;
};

struct XInputBatteryInfoRaw {
    BYTE BatteryType;
    BYTE BatteryLevel;
};

using FnXInputGetState = DWORD(WINAPI*)(DWORD, XInputStateRaw*);
using FnXInputGetStateEx = DWORD(WINAPI*)(DWORD, XInputStateRaw*);
using FnXInputGetCapabilities = DWORD(WINAPI*)(DWORD, DWORD, XInputCapabilitiesRaw*);
using FnXInputGetBatteryInformation = DWORD(WINAPI*)(DWORD, BYTE, XInputBatteryInfoRaw*);
using FnDirectInput8Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);

struct ScopedHandle {
    HANDLE handle = INVALID_HANDLE_VALUE;
    explicit ScopedHandle(HANDLE h = INVALID_HANDLE_VALUE) : handle(h) {}
    ~ScopedHandle() {
        if (handle != INVALID_HANDLE_VALUE && handle != nullptr) {
            CloseHandle(handle);
        }
    }
    bool valid() const { return handle != INVALID_HANDLE_VALUE && handle != nullptr; }
};

struct ScopedHModule {
    HMODULE mod = nullptr;
    explicit ScopedHModule(const wchar_t* name) {
        if (name) mod = LoadLibraryW(name);
    }
    ~ScopedHModule() {
        if (mod) FreeLibrary(mod);
    }
};

std::string FormatWin32Error(DWORD err) {
    if (err == 0) return "OK";
    LPWSTR msgBuf = nullptr;
    const DWORD len = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
        reinterpret_cast<LPWSTR>(&msgBuf), 0, nullptr);
    std::string text;
    if (len > 0 && msgBuf) {
        text = WideToUtf8(std::wstring(msgBuf, len));
        while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ')) {
            text.pop_back();
        }
    }
    if (msgBuf) LocalFree(msgBuf);
    if (text.empty()) {
        return "Win32Error(" + std::to_string(err) + ")";
    }
    return text + " (" + std::to_string(err) + ")";
}

std::string QueryModuleFileVersion(HMODULE mod) {
    if (!mod) return {};
    WCHAR path[MAX_PATH]{};
    if (GetModuleFileNameW(mod, path, MAX_PATH) == 0) return {};
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path, &ignored);
    if (size == 0 || size > 1024 * 1024) return {};
    std::vector<BYTE> buf(size);
    if (!GetFileVersionInfoW(path, 0, size, buf.data())) return {};
    VS_FIXEDFILEINFO* info = nullptr;
    UINT len = 0;
    if (VerQueryValueW(buf.data(), L"\\", reinterpret_cast<void**>(&info), &len) && info && len >= sizeof(*info)) {
        char ver[64]{};
        std::snprintf(ver, sizeof(ver), "%u.%u.%u.%u",
                      HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
                      HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
        return std::string(ver);
    }
    return {};
}

bool IsGamepadHidUsage(uint16_t usagePage, uint16_t usage) {
    return usagePage == 0x0001 && (usage == 0x0004 || usage == 0x0005 || usage == 0x0008);
}

bool ReadDevNodeString(DEVINST inst, const DEVPROPKEY& key, std::string& out) {
    out.clear();
    DEVPROPTYPE pt = 0;
    ULONG needed = 0;
    const CONFIGRET cr = CM_Get_DevNode_PropertyW(inst, &key, &pt, nullptr, &needed, 0);
    if ((cr != CR_BUFFER_SMALL && cr != CR_SUCCESS) || needed == 0 || needed > 65536) {
        return false;
    }
    std::vector<BYTE> buf(needed, 0);
    if (CM_Get_DevNode_PropertyW(inst, &key, &pt, buf.data(), &needed, 0) != CR_SUCCESS) {
        return false;
    }
    if (pt == DEVPROP_TYPE_STRING || pt == DEVPROP_TYPE_STRING_LIST) {
        const auto* w = reinterpret_cast<const wchar_t*>(buf.data());
        const size_t maxChars = needed / sizeof(wchar_t);
        size_t len = 0;
        while (len < maxChars && w[len] != L'\0') ++len;
        out = TrimNullsAndSpaces(WideToUtf8(std::wstring(w, len)));
        return !out.empty();
    }
    return false;
}

std::vector<std::string> ReadDevNodeMultiSz(DEVINST inst, const DEVPROPKEY& key) {
    std::vector<std::string> items;
    DEVPROPTYPE pt = 0;
    ULONG needed = 0;
    const CONFIGRET cr = CM_Get_DevNode_PropertyW(inst, &key, &pt, nullptr, &needed, 0);
    if ((cr != CR_BUFFER_SMALL && cr != CR_SUCCESS) || needed < sizeof(wchar_t) || needed > 131072) {
        return items;
    }
    std::vector<BYTE> buf(needed + sizeof(wchar_t), 0);
    if (CM_Get_DevNode_PropertyW(inst, &key, &pt, buf.data(), &needed, 0) != CR_SUCCESS) {
        return items;
    }
    const auto* w = reinterpret_cast<const wchar_t*>(buf.data());
    const size_t totalChars = needed / sizeof(wchar_t);
    size_t pos = 0;
    while (pos < totalChars && w[pos] != L'\0') {
        size_t end = pos;
        while (end < totalChars && w[end] != L'\0') ++end;
        std::string s = TrimNullsAndSpaces(WideToUtf8(std::wstring(w + pos, end - pos)));
        if (!s.empty()) items.push_back(std::move(s));
        pos = end + 1;
    }
    return items;
}

bool ReadDevNodeGuid(DEVINST inst, const DEVPROPKEY& key, GUID& outGuid) {
    outGuid = GUID_NULL;
    DEVPROPTYPE pt = 0;
    ULONG len = sizeof(GUID);
    return CM_Get_DevNode_PropertyW(inst, &key, &pt, reinterpret_cast<PBYTE>(&outGuid), &len, 0) == CR_SUCCESS &&
           outGuid != GUID_NULL;
}

bool ReadDevNodeUInt32(DEVINST inst, const DEVPROPKEY& key, uint32_t& outVal) {
    outVal = 0;
    DEVPROPTYPE pt = 0;
    ULONG len = sizeof(uint32_t);
    return CM_Get_DevNode_PropertyW(inst, &key, &pt, reinterpret_cast<PBYTE>(&outVal), &len, 0) == CR_SUCCESS;
}

std::string ReadDevNodeFileTimeDate(DEVINST inst, const DEVPROPKEY& key) {
    FILETIME ft{};
    DEVPROPTYPE pt = 0;
    ULONG len = sizeof(FILETIME);
    if (CM_Get_DevNode_PropertyW(inst, &key, &pt, reinterpret_cast<PBYTE>(&ft), &len, 0) != CR_SUCCESS) {
        return {};
    }
    if (ft.dwHighDateTime == 0 && ft.dwLowDateTime == 0) return {};
    SYSTEMTIME st{};
    if (!FileTimeToSystemTime(&ft, &st)) return {};
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
    return std::string(buf);
}

void CollectUniqueReportIds(
    const std::vector<HidValueCapDump>& valueCaps,
    const std::vector<HidButtonCapDump>& buttonCaps,
    std::vector<uint8_t>& outIds) {
    std::set<uint8_t> ids;
    for (const auto& c : valueCaps) ids.insert(c.reportId);
    for (const auto& c : buttonCaps) ids.insert(c.reportId);
    outIds.assign(ids.begin(), ids.end());
}

void ReadHidValueCapsForType(
    PHIDP_PREPARSED_DATA preparsed,
    HIDP_REPORT_TYPE reportType,
    USHORT expectedCount,
    std::vector<HidValueCapDump>& out) {
    if (expectedCount == 0) return;
    USHORT count = expectedCount;
    std::vector<HIDP_VALUE_CAPS> caps(count);
    if (HidP_GetValueCaps(reportType, caps.data(), &count, preparsed) != HIDP_STATUS_SUCCESS) {
        return;
    }
    caps.resize(count);
    out.reserve(count);
    for (const auto& c : caps) {
        HidValueCapDump item;
        item.usagePage = c.UsagePage;
        item.usagePageName = DecodeHidUsagePage(c.UsagePage);
        item.isRange = c.IsRange != 0;
        item.usageMin = item.isRange ? c.Range.UsageMin : c.NotRange.Usage;
        item.usageMax = item.isRange ? c.Range.UsageMax : c.NotRange.Usage;
        item.usageName = item.isRange
            ? (DecodeHidUsage(c.UsagePage, item.usageMin) + " .. " + DecodeHidUsage(c.UsagePage, item.usageMax))
            : DecodeHidUsage(c.UsagePage, item.usageMin);
        item.reportId = c.ReportID;
        item.bitSize = c.BitSize;
        item.reportCount = c.ReportCount;
        item.logicalMin = c.LogicalMin;
        item.logicalMax = c.LogicalMax;
        item.physicalMin = c.PhysicalMin;
        item.physicalMax = c.PhysicalMax;
        item.units = c.Units;
        item.isAbsolute = c.IsAbsolute != 0;
        item.hasNull = c.HasNull != 0;
        item.linkCollection = c.LinkCollection;
        out.push_back(std::move(item));
    }
}

void ReadHidButtonCapsForType(
    PHIDP_PREPARSED_DATA preparsed,
    HIDP_REPORT_TYPE reportType,
    USHORT expectedCount,
    std::vector<HidButtonCapDump>& out) {
    if (expectedCount == 0) return;
    USHORT count = expectedCount;
    std::vector<HIDP_BUTTON_CAPS> caps(count);
    if (HidP_GetButtonCaps(reportType, caps.data(), &count, preparsed) != HIDP_STATUS_SUCCESS) {
        return;
    }
    caps.resize(count);
    out.reserve(count);
    for (const auto& c : caps) {
        HidButtonCapDump item;
        item.usagePage = c.UsagePage;
        item.usagePageName = DecodeHidUsagePage(c.UsagePage);
        item.isRange = c.IsRange != 0;
        item.usageMin = item.isRange ? c.Range.UsageMin : c.NotRange.Usage;
        item.usageMax = item.isRange ? c.Range.UsageMax : c.NotRange.Usage;
        item.dataIndexMin = item.isRange ? c.Range.DataIndexMin : c.NotRange.DataIndex;
        item.dataIndexMax = item.isRange ? c.Range.DataIndexMax : c.NotRange.DataIndex;
        item.count = (item.isRange && item.usageMax >= item.usageMin)
            ? static_cast<uint16_t>(item.usageMax - item.usageMin + 1)
            : 1;
        item.usageName = item.isRange
            ? (DecodeHidUsage(c.UsagePage, item.usageMin) + " .. " + DecodeHidUsage(c.UsagePage, item.usageMax))
            : DecodeHidUsage(c.UsagePage, item.usageMin);
        item.reportId = c.ReportID;
        item.linkCollection = c.LinkCollection;
        out.push_back(std::move(item));
    }
}

struct DirectInputEnumContext {
    IDirectInput8W* di = nullptr;
    std::vector<DirectInputDeviceDump>* out = nullptr;
};

BOOL CALLBACK DirectInputEnumCallback(LPCDIDEVICEINSTANCEW instance, LPVOID ref) {
    auto* ctx = reinterpret_cast<DirectInputEnumContext*>(ref);
    if (!ctx || !ctx->di || !ctx->out || !instance) {
        return DIENUM_CONTINUE;
    }

    DirectInputDeviceDump item;
    item.instanceGuid = FormatGuidHyphenated(instance->guidInstance);
    item.productGuid = FormatGuidHyphenated(instance->guidProduct);
    item.vendorId = LOWORD(instance->guidProduct.Data1);
    item.productId = HIWORD(instance->guidProduct.Data1);
    item.productName = TrimNullsAndSpaces(WideToUtf8(instance->tszProductName));
    item.instanceName = TrimNullsAndSpaces(WideToUtf8(instance->tszInstanceName));
    item.devType = instance->dwDevType;
    item.devTypeName = DecodeDirectInputDevType(instance->dwDevType);

    IDirectInputDevice8W* dev = nullptr;
    if (SUCCEEDED(ctx->di->CreateDevice(instance->guidInstance, &dev, nullptr)) && dev) {
        DIDEVCAPS caps{};
        caps.dwSize = sizeof(caps);
        if (SUCCEEDED(dev->GetCapabilities(&caps))) {
            item.capsFlags = caps.dwFlags;
            item.capsFlagNames = DecodeDirectInputCapsFlags(caps.dwFlags);
            item.axes = caps.dwAxes;
            item.buttons = caps.dwButtons;
            item.povs = caps.dwPOVs;
            item.ffSamplePeriod = caps.dwFFSamplePeriod;
            item.ffMinTimeResolution = caps.dwFFMinTimeResolution;
            item.firmwareRevision = caps.dwFirmwareRevision;
            item.hardwareRevision = caps.dwHardwareRevision;
            item.ffDriverVersion = caps.dwFFDriverVersion;
        }

        DIPROPGUIDANDPATH gp{};
        gp.diph.dwSize = sizeof(DIPROPGUIDANDPATH);
        gp.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        gp.diph.dwHow = DIPH_DEVICE;
        gp.diph.dwObj = 0;
        if (SUCCEEDED(dev->GetProperty(DIPROP_GUIDANDPATH, &gp.diph))) {
            const std::wstring hidPathW = gp.wszPath;
            item.hidPath = TrimNullsAndSpaces(WideToUtf8(hidPathW));
            item.isXInputIG = ToLowerAscii(item.hidPath).find("ig_") != std::string::npos;

            DEVPROPTYPE pt = 0;
            ULONG sz = sizeof(GUID);
            if (!hidPathW.empty() &&
                CM_Get_Device_Interface_PropertyW(
                    hidPathW.c_str(), &DEVPKEY_Device_ContainerId, &pt,
                    reinterpret_cast<PBYTE>(&item.containerId), &sz, 0) == CR_SUCCESS) {
                item.containerIdStr = DeviceFilter::FormatCompactGuid(item.containerId);
            }
        }

        DIPROPDWORD joyId{};
        joyId.diph.dwSize = sizeof(DIPROPDWORD);
        joyId.diph.dwHeaderSize = sizeof(DIPROPHEADER);
        joyId.diph.dwHow = DIPH_DEVICE;
        joyId.diph.dwObj = 0;
        if (SUCCEEDED(dev->GetProperty(DIPROP_JOYSTICKID, &joyId.diph))) {
            item.joystickId = static_cast<int>(joyId.dwData);
        }

        dev->Release();
    }

    ctx->out->push_back(std::move(item));
    return DIENUM_CONTINUE;
}

DevNodeDump InspectDevNode(DEVINST devInst, bool inContainer) {
    DevNodeDump node;
    node.devInst = devInst;
    node.inContainer = inContainer;

    WCHAR idBuf[MAX_DEVICE_ID_LEN]{};
    if (CM_Get_Device_IDW(devInst, idBuf, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS && idBuf[0] != L'\0') {
        node.instanceId = TrimNullsAndSpaces(WideToUtf8(idBuf));
    }

    DEVINST parentInst = 0;
    if (CM_Get_Parent(&parentInst, devInst, 0) == CR_SUCCESS && parentInst != 0) {
        WCHAR parentBuf[MAX_DEVICE_ID_LEN]{};
        if (CM_Get_Device_IDW(parentInst, parentBuf, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS && parentBuf[0] != L'\0') {
            node.parentInstanceId = TrimNullsAndSpaces(WideToUtf8(parentBuf));
        }
    }

    ReadDevNodeString(devInst, DEVPKEY_Device_FriendlyName, node.friendlyName);
    ReadDevNodeString(devInst, DEVPKEY_Device_DeviceDesc, node.deviceDesc);
    ReadDevNodeString(devInst, DEVPKEY_Device_BusReportedDeviceDesc, node.busReportedDeviceDesc);
    ReadDevNodeString(devInst, DEVPKEY_Device_Manufacturer, node.manufacturer);
    ReadDevNodeString(devInst, DEVPKEY_Device_Class, node.className);
    GUID classGuid = GUID_NULL;
    if (ReadDevNodeGuid(devInst, DEVPKEY_Device_ClassGuid, classGuid)) {
        node.classGuid = FormatGuidHyphenated(classGuid);
    }
    ReadDevNodeString(devInst, DEVPKEY_Device_EnumeratorName, node.enumerator);
    ReadDevNodeString(devInst, DEVPKEY_Device_Service, node.service);
    node.upperFilters = ReadDevNodeMultiSz(devInst, DEVPKEY_Device_UpperFilters);
    node.lowerFilters = ReadDevNodeMultiSz(devInst, DEVPKEY_Device_LowerFilters);
    ReadDevNodeString(devInst, DEVPKEY_Device_Driver, node.driverKey);
    ReadDevNodeString(devInst, DEVPKEY_Device_DriverVersion, node.driverVersion);
    node.driverDate = ReadDevNodeFileTimeDate(devInst, DEVPKEY_Device_DriverDate);
    ReadDevNodeString(devInst, DEVPKEY_Device_DriverProvider, node.driverProvider);
    ReadDevNodeString(devInst, DEVPKEY_Device_DriverInfPath, node.driverInfPath);
    ReadDevNodeString(devInst, DEVPKEY_Device_DriverInfSection, node.driverInfSection);
    ReadDevNodeString(devInst, DEVPKEY_Device_LocationInfo, node.locationInfo);
    node.locationPaths = ReadDevNodeMultiSz(devInst, DEVPKEY_Device_LocationPaths);
    node.hardwareIds = ReadDevNodeMultiSz(devInst, DEVPKEY_Device_HardwareIds);
    node.compatibleIds = ReadDevNodeMultiSz(devInst, DEVPKEY_Device_CompatibleIds);
    node.hasDeviceAddress = ReadDevNodeUInt32(devInst, DEVPKEY_Device_Address, node.deviceAddress);

    ULONG status = 0;
    ULONG problem = 0;
    const CONFIGRET cr = CM_Get_DevNode_Status(&status, &problem, devInst, 0);
    if (cr == CR_SUCCESS) {
        node.status = status;
        node.statusFlags = DecodeDevNodeStatusFlags(status);
        node.problemCode = problem;
        node.problemName = DecodeCmProblemCode(problem);
        // CR_SUCCESS 表示当前在位（含禁用/故障节点）；DN_STARTED 单独记录驱动是否已启动
        node.isPresent = true;
        node.isStarted = (status & DN_STARTED) != 0;
    } else {
        node.problemName = "UNAVAILABLE";
        node.isPresent = false;
        node.isStarted = false;
    }

    return node;
}

const char* DecodeUsbConnectionStatus(USB_CONNECTION_STATUS status) {
    switch (status) {
    case NoDeviceConnected: return "NoDeviceConnected";
    case DeviceConnected: return "DeviceConnected";
    case DeviceFailedEnumeration: return "DeviceFailedEnumeration";
    case DeviceGeneralFailure: return "DeviceGeneralFailure";
    case DeviceCausedOvercurrent: return "DeviceCausedOvercurrent";
    case DeviceNotEnoughPower: return "DeviceNotEnoughPower";
    case DeviceNotEnoughBandwidth: return "DeviceNotEnoughBandwidth";
    case DeviceHubNestedTooDeeply: return "DeviceHubNestedTooDeeply";
    case DeviceInLegacyHub: return "DeviceInLegacyHub";
    case DeviceEnumerating: return "DeviceEnumerating";
    case DeviceReset: return "DeviceReset";
    default: return "Unknown";
    }
}

void AddUniqueTokenLocal(std::vector<std::string>& list, const std::string& token) {
    if (token.empty()) return;
    if (std::find(list.begin(), list.end(), token) == list.end()) {
        list.push_back(token);
    }
}

bool IsDevNodeBusOrHub(DEVINST inst) {
    if (inst == 0) return true;
    WCHAR idBuf[MAX_DEVICE_ID_LEN]{};
    std::string instanceId;
    if (CM_Get_Device_IDW(inst, idBuf, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS && idBuf[0] != L'\0') {
        instanceId = TrimNullsAndSpaces(WideToUtf8(idBuf));
    }
    std::string enumerator;
    std::string service;
    std::string className;
    ReadDevNodeString(inst, DEVPKEY_Device_EnumeratorName, enumerator);
    ReadDevNodeString(inst, DEVPKEY_Device_Service, service);
    ReadDevNodeString(inst, DEVPKEY_Device_Class, className);
    const auto hwIds = ReadDevNodeMultiSz(inst, DEVPKEY_Device_HardwareIds);
    const auto compatIds = ReadDevNodeMultiSz(inst, DEVPKEY_Device_CompatibleIds);
    return IsSystemBusOrHubDevNode(instanceId, enumerator, service, className, hwIds, compatIds);
}

DEVINST FindPhysicalDeviceRootDevInst(DEVINST seedInst) {
    if (seedInst == 0) return 0;
    DEVINST candidate = seedInst;
    for (int hop = 0; hop < 12; ++hop) {
        DEVINST parent = 0;
        if (CM_Get_Parent(&parent, candidate, 0) != CR_SUCCESS || parent == 0) {
            break;
        }
        if (IsDevNodeBusOrHub(parent)) {
            break;
        }
        candidate = parent;
    }
    return candidate;
}

std::string QueryDevInstIdUtf8(DEVINST inst) {
    if (inst == 0) return {};
    WCHAR idBuf[MAX_DEVICE_ID_LEN]{};
    if (CM_Get_Device_IDW(inst, idBuf, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS && idBuf[0] != L'\0') {
        return TrimNullsAndSpaces(WideToUtf8(idBuf));
    }
    return {};
}

bool IsDevInstPresent(DEVINST inst) {
    ULONG status = 0;
    ULONG problem = 0;
    return CM_Get_DevNode_Status(&status, &problem, inst, 0) == CR_SUCCESS;
}

} // namespace

// ─── 公共字符串与格式化工具 ────────────────────────────────────────

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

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

std::string TrimNullsAndSpaces(std::string s) {
    while (!s.empty() && (s.back() == '\0' || s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    return start > 0 ? s.substr(start) : s;
}

std::string NormalizeDevicePathKey(std::string path) {
    path = ToLowerAscii(TrimNullsAndSpaces(std::move(path)));
    if (path.rfind("\\??\\", 0) == 0) {
        path.replace(0, 4, "\\\\?\\");
    }
    return path;
}

std::string FormatHex(uint32_t value, int width) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "0x%0*X", width, static_cast<unsigned>(value));
    return std::string(buf);
}

std::string FormatHexU64(uint64_t value) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "0x%016llX", static_cast<unsigned long long>(value));
    return std::string(buf);
}

std::string FormatGuidHyphenated(const GUID& guid) {
    if (guid == GUID_NULL) return {};
    WCHAR buf[64]{};
    if (StringFromGUID2(guid, buf, 64) > 0) {
        return WideToUtf8(buf);
    }
    return {};
}

std::string FormatIsoUtcNow() {
    std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_s(&utc, &now);
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                  utc.tm_hour, utc.tm_min, utc.tm_sec);
    return std::string(buf);
}

// ─── HID / XInput / DirectInput / PnP / USB 采集器 ─────────────────

void PopulateDeepHidMetadata(HidInterfaceDump& entry) {
    // 仅以只读/零访问权限打开，不发送任何 Output/Feature 报告，确保零干扰采集
    ScopedHandle hQuery(CreateFileW(
        entry.pathW.c_str(), 0,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr));
    if (!hQuery.valid()) {
        entry.queryOpenOk = false;
        entry.queryOpenErrorCode = GetLastError();
        entry.queryOpenError = FormatWin32Error(entry.queryOpenErrorCode);
        return;
    }
    entry.queryOpenOk = true;
    entry.queryOpenError = "OK";

    {
        ScopedHandle hRead(CreateFileW(
            entry.pathW.c_str(), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr));
        if (hRead.valid()) {
            entry.readAccessOk = true;
            entry.readAccessError = "OK";
        } else {
            entry.readAccessOk = false;
            entry.readAccessErrorCode = GetLastError();
            entry.readAccessError = FormatWin32Error(entry.readAccessErrorCode);
        }
    }

    HIDD_ATTRIBUTES attrs{};
    attrs.Size = sizeof(attrs);
    if (HidD_GetAttributes(hQuery.handle, &attrs)) {
        entry.vendorId = attrs.VendorID;
        entry.productId = attrs.ProductID;
        entry.versionNumber = attrs.VersionNumber;
    }

    WCHAR strBuf[256]{};
    if (HidD_GetManufacturerString(hQuery.handle, strBuf, sizeof(strBuf))) {
        entry.manufacturerString = TrimNullsAndSpaces(WideToUtf8(strBuf));
    }
    ZeroMemory(strBuf, sizeof(strBuf));
    if (HidD_GetProductString(hQuery.handle, strBuf, sizeof(strBuf))) {
        entry.productString = TrimNullsAndSpaces(WideToUtf8(strBuf));
    }
    ZeroMemory(strBuf, sizeof(strBuf));
    if (HidD_GetSerialNumberString(hQuery.handle, strBuf, sizeof(strBuf))) {
        entry.serialNumberString = TrimNullsAndSpaces(WideToUtf8(strBuf));
    }

    ULONG numBufs = 0;
    if (HidD_GetNumInputBuffers(hQuery.handle, &numBufs)) {
        entry.inputBufferCount = numBufs;
    }

    PHIDP_PREPARSED_DATA preparsed = nullptr;
    if (!HidD_GetPreparsedData(hQuery.handle, &preparsed) || !preparsed) {
        return;
    }

    HIDP_CAPS caps{};
    if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
        entry.hasCaps = true;
        entry.usagePage = caps.UsagePage;
        entry.usagePageName = DecodeHidUsagePage(caps.UsagePage);
        entry.usage = caps.Usage;
        entry.usageName = DecodeHidUsage(caps.UsagePage, caps.Usage);
        entry.isGamepadClass = entry.isGamepadClass || IsGamepadHidUsage(caps.UsagePage, caps.Usage);

        entry.inputReportByteLength = caps.InputReportByteLength;
        entry.outputReportByteLength = caps.OutputReportByteLength;
        entry.featureReportByteLength = caps.FeatureReportByteLength;
        entry.numberLinkCollectionNodes = caps.NumberLinkCollectionNodes;
        entry.numberInputButtonCaps = caps.NumberInputButtonCaps;
        entry.numberInputValueCaps = caps.NumberInputValueCaps;
        entry.numberInputDataIndices = caps.NumberInputDataIndices;
        entry.numberOutputButtonCaps = caps.NumberOutputButtonCaps;
        entry.numberOutputValueCaps = caps.NumberOutputValueCaps;
        entry.numberOutputDataIndices = caps.NumberOutputDataIndices;
        entry.numberFeatureButtonCaps = caps.NumberFeatureButtonCaps;
        entry.numberFeatureValueCaps = caps.NumberFeatureValueCaps;
        entry.numberFeatureDataIndices = caps.NumberFeatureDataIndices;

        if (caps.NumberLinkCollectionNodes > 0) {
            ULONG lcCount = caps.NumberLinkCollectionNodes;
            std::vector<HIDP_LINK_COLLECTION_NODE> nodes(lcCount);
            if (HidP_GetLinkCollectionNodes(nodes.data(), &lcCount, preparsed) == HIDP_STATUS_SUCCESS) {
                nodes.resize(lcCount);
                entry.linkCollections.reserve(lcCount);
                for (ULONG idx = 0; idx < lcCount; ++idx) {
                    const auto& n = nodes[idx];
                    HidLinkCollectionDump lc;
                    lc.index = static_cast<uint16_t>(idx);
                    lc.usagePage = n.LinkUsagePage;
                    lc.usagePageName = DecodeHidUsagePage(n.LinkUsagePage);
                    lc.usage = n.LinkUsage;
                    lc.usageName = DecodeHidUsage(n.LinkUsagePage, n.LinkUsage);
                    lc.parent = n.Parent;
                    lc.numberOfChildren = n.NumberOfChildren;
                    lc.nextSibling = n.NextSibling;
                    lc.firstChild = n.FirstChild;
                    lc.collectionType = static_cast<uint8_t>(n.CollectionType);
                    lc.collectionTypeName = DecodeLinkCollectionType(lc.collectionType);
                    lc.isAlias = n.IsAlias != 0;
                    entry.linkCollections.push_back(std::move(lc));
                }
            }
        }

        ReadHidValueCapsForType(preparsed, HidP_Input, caps.NumberInputValueCaps, entry.inputValueCaps);
        ReadHidValueCapsForType(preparsed, HidP_Output, caps.NumberOutputValueCaps, entry.outputValueCaps);
        ReadHidValueCapsForType(preparsed, HidP_Feature, caps.NumberFeatureValueCaps, entry.featureValueCaps);
        ReadHidButtonCapsForType(preparsed, HidP_Input, caps.NumberInputButtonCaps, entry.inputButtonCaps);
        ReadHidButtonCapsForType(preparsed, HidP_Output, caps.NumberOutputButtonCaps, entry.outputButtonCaps);
        ReadHidButtonCapsForType(preparsed, HidP_Feature, caps.NumberFeatureButtonCaps, entry.featureButtonCaps);

        CollectUniqueReportIds(entry.inputValueCaps, entry.inputButtonCaps, entry.inputReportIds);
        CollectUniqueReportIds(entry.outputValueCaps, entry.outputButtonCaps, entry.outputReportIds);
        CollectUniqueReportIds(entry.featureValueCaps, entry.featureButtonCaps, entry.featureReportIds);
    }

    HidD_FreePreparsedData(preparsed);
}

std::unordered_map<std::string, RawInputHidEntry> EnumerateRawInputHidMap() {
    std::unordered_map<std::string, RawInputHidEntry> result;
    UINT numDevices = 0;
    if (GetRawInputDeviceList(nullptr, &numDevices, sizeof(RAWINPUTDEVICELIST)) != 0 || numDevices == 0) {
        return result;
    }
    std::vector<RAWINPUTDEVICELIST> list(numDevices);
    const UINT actual = GetRawInputDeviceList(list.data(), &numDevices, sizeof(RAWINPUTDEVICELIST));
    if (actual == static_cast<UINT>(-1)) {
        return result;
    }
    for (UINT i = 0; i < actual; ++i) {
        if (list[i].dwType != RIM_TYPEHID) continue;
        UINT nameLen = 0;
        GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, nullptr, &nameLen);
        if (nameLen == 0) continue;
        std::wstring pathW(nameLen, L'\0');
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, pathW.data(), &nameLen) == static_cast<UINT>(-1)) {
            continue;
        }
        while (!pathW.empty() && pathW.back() == L'\0') pathW.pop_back();

        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT infoSize = sizeof(info);
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &infoSize) == static_cast<UINT>(-1)) {
            continue;
        }
        if (info.dwType != RIM_TYPEHID) continue;

        RawInputHidEntry entry;
        entry.devicePath = WideToUtf8(pathW);
        entry.vendorId = static_cast<uint16_t>(info.hid.dwVendorId);
        entry.productId = static_cast<uint16_t>(info.hid.dwProductId);
        entry.versionNumber = static_cast<uint16_t>(info.hid.dwVersionNumber);
        entry.usagePage = info.hid.usUsagePage;
        entry.usage = info.hid.usUsage;

        result[NormalizeDevicePathKey(entry.devicePath)] = std::move(entry);
    }
    return result;
}

std::vector<HidInterfaceDump> EnumerateAllPresentHidBasics(
    const std::unordered_map<std::string, RawInputHidEntry>& rawInputMap) {
    std::vector<HidInterfaceDump> list;
    HDEVINFO devInfo = SetupDiGetClassDevsW(
        &kGuidDevInterfaceHid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE) {
        return list;
    }

    SP_DEVICE_INTERFACE_DATA ifaceData{};
    ifaceData.cbSize = sizeof(ifaceData);
    for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &kGuidDevInterfaceHid, idx, &ifaceData); ++idx) {
        DWORD reqSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, nullptr, 0, &reqSize, nullptr);
        if (reqSize == 0 || reqSize > 16384) continue;

        std::vector<BYTE> detailBuf(reqSize);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detailBuf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA devInfoData{};
        devInfoData.cbSize = sizeof(devInfoData);
        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, detail, reqSize, nullptr, &devInfoData)) {
            continue;
        }

        HidInterfaceDump entry;
        entry.pathW = detail->DevicePath;
        entry.path = WideToUtf8(entry.pathW);

        const std::string key = NormalizeDevicePathKey(entry.path);
        const auto rawIt = rawInputMap.find(key);
        if (rawIt != rawInputMap.end()) {
            entry.inRawInput = true;
            entry.vendorId = rawIt->second.vendorId;
            entry.productId = rawIt->second.productId;
            entry.versionNumber = rawIt->second.versionNumber;
            entry.usagePage = rawIt->second.usagePage;
            entry.usage = rawIt->second.usage;
            entry.isGamepadClass = IsGamepadHidUsage(entry.usagePage, entry.usage);
        }

        DEVPROPTYPE pt = 0;
        ULONG sz = sizeof(GUID);
        if (CM_Get_Device_Interface_PropertyW(
                entry.pathW.c_str(), &DEVPKEY_Device_ContainerId, &pt,
                reinterpret_cast<PBYTE>(&entry.containerId), &sz, 0) == CR_SUCCESS) {
            entry.containerIdStr = DeviceFilter::FormatCompactGuid(entry.containerId);
        }

        WCHAR instBuf[512]{};
        ULONG instSz = sizeof(instBuf);
        if (CM_Get_Device_Interface_PropertyW(
                entry.pathW.c_str(), &DEVPKEY_Device_InstanceId, &pt,
                reinterpret_cast<PBYTE>(instBuf), &instSz, 0) == CR_SUCCESS && instBuf[0] != L'\0') {
            entry.instanceId = WideToUtf8(instBuf);
        }

        if (!entry.inRawInput) {
            ScopedHandle hProbe(CreateFileW(
                entry.pathW.c_str(), 0,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr, OPEN_EXISTING, 0, nullptr));
            if (hProbe.valid()) {
                HIDD_ATTRIBUTES attrs{};
                attrs.Size = sizeof(attrs);
                if (HidD_GetAttributes(hProbe.handle, &attrs)) {
                    entry.vendorId = attrs.VendorID;
                    entry.productId = attrs.ProductID;
                    entry.versionNumber = attrs.VersionNumber;
                }
                PHIDP_PREPARSED_DATA preparsed = nullptr;
                if (HidD_GetPreparsedData(hProbe.handle, &preparsed) && preparsed) {
                    HIDP_CAPS caps{};
                    if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
                        entry.usagePage = caps.UsagePage;
                        entry.usage = caps.Usage;
                        entry.isGamepadClass = IsGamepadHidUsage(caps.UsagePage, caps.Usage);
                    }
                    HidD_FreePreparsedData(preparsed);
                }
            }
        }

        list.push_back(std::move(entry));
    }

    SetupDiDestroyDeviceInfoList(devInfo);
    return list;
}

std::vector<XInputSlotDump> EnumerateXInputSlots(XInputRuntimeSummary& summary) {
    std::vector<XInputSlotDump> slots;
    const wchar_t* dllCandidates[] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
    HMODULE mod = nullptr;
    std::wstring loadedName;
    for (const wchar_t* dll : dllCandidates) {
        mod = LoadLibraryW(dll);
        if (mod) {
            loadedName = dll;
            break;
        }
    }
    if (!mod) {
        return slots;
    }

    summary.available = true;
    summary.loadedDll = WideToUtf8(loadedName);
    summary.dllVersion = QueryModuleFileVersion(mod);

    const auto pGetState = reinterpret_cast<FnXInputGetState>(GetProcAddress(mod, "XInputGetState"));
    const auto pGetStateEx = reinterpret_cast<FnXInputGetStateEx>(GetProcAddress(mod, reinterpret_cast<LPCSTR>(100)));
    const auto pGetCaps = reinterpret_cast<FnXInputGetCapabilities>(GetProcAddress(mod, "XInputGetCapabilities"));
    const auto pGetBattery = reinterpret_cast<FnXInputGetBatteryInformation>(GetProcAddress(mod, "XInputGetBatteryInformation"));

    summary.supportsGuideButton = (pGetStateEx != nullptr);
    summary.supportsBatteryQuery = (pGetBattery != nullptr);

    if (pGetState || pGetStateEx) {
        for (DWORD idx = 0; idx < 4; ++idx) {
            XInputStateRaw st{};
            const DWORD res = pGetStateEx ? pGetStateEx(idx, &st) : pGetState(idx, &st);
            if (res != ERROR_SUCCESS) continue;

            XInputSlotDump slot;
            slot.userIndex = static_cast<int>(idx);
            slot.packetNumber = st.dwPacketNumber;

            if (pGetCaps) {
                XInputCapabilitiesRaw caps{};
                if (pGetCaps(idx, 0, &caps) == ERROR_SUCCESS) {
                    slot.type = caps.Type;
                    slot.subType = caps.SubType;
                    slot.subTypeName = DecodeXInputSubType(caps.SubType);
                    slot.flags = caps.Flags;
                    slot.flagNames = DecodeXInputCapsFlags(caps.Flags);
                    slot.supportedButtonsMask = caps.Gamepad.wButtons;
                    slot.leftMotorResolution = caps.Vibration.wLeftMotorSpeed;
                    slot.rightMotorResolution = caps.Vibration.wRightMotorSpeed;
                    slot.supportsVibration =
                        caps.Vibration.wLeftMotorSpeed > 0 || caps.Vibration.wRightMotorSpeed > 0;
                }
            }

            if (pGetBattery) {
                XInputBatteryInfoRaw bat{};
                if (pGetBattery(idx, 0 /* BATTERY_DEVTYPE_GAMEPAD */, &bat) == ERROR_SUCCESS) {
                    slot.batteryQueryAvailable = true;
                    slot.batteryType = bat.BatteryType;
                    slot.batteryTypeName = DecodeXInputBatteryType(bat.BatteryType);
                    slot.batteryLevel = bat.BatteryLevel;
                    slot.batteryLevelName = DecodeXInputBatteryLevel(bat.BatteryLevel);
                }
            }
            slots.push_back(std::move(slot));
        }
    }

    FreeLibrary(mod);
    return slots;
}

std::vector<DirectInputDeviceDump> EnumerateDirectInputDevices(bool& outAvailable) {
    outAvailable = false;
    std::vector<DirectInputDeviceDump> devices;
    ScopedHModule dinputMod(L"dinput8.dll");
    if (!dinputMod.mod) return devices;

    const auto pCreate = reinterpret_cast<FnDirectInput8Create>(
        GetProcAddress(dinputMod.mod, "DirectInput8Create"));
    if (!pCreate) return devices;

    IDirectInput8W* di = nullptr;
    if (FAILED(pCreate(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, kIidDirectInput8W,
                       reinterpret_cast<LPVOID*>(&di), nullptr)) || !di) {
        return devices;
    }

    outAvailable = true;
    DirectInputEnumContext ctx{ di, &devices };
    di->EnumDevices(DI8DEVCLASS_GAMECTRL, DirectInputEnumCallback, &ctx, DIEDFL_ATTACHEDONLY);
    di->Release();
    return devices;
}

std::string ResolveInstanceIdFromDevicePath(const std::string& devicePath, bool includePhantomNodes) {
    if (devicePath.empty()) return {};
    const std::wstring widePath = Utf8ToWide(devicePath);
    if (widePath.empty()) return {};

    DEVPROPTYPE pt = 0;
    WCHAR instBuf[MAX_DEVICE_ID_LEN]{};
    ULONG instSz = sizeof(instBuf);
    if (CM_Get_Device_Interface_PropertyW(
            widePath.c_str(), &DEVPKEY_Device_InstanceId, &pt,
            reinterpret_cast<PBYTE>(instBuf), &instSz, 0) == CR_SUCCESS &&
        instBuf[0] != L'\0') {
        return TrimNullsAndSpaces(WideToUtf8(instBuf));
    }

    const ULONG locateFlags = includePhantomNodes ? CM_LOCATE_DEVNODE_PHANTOM : CM_LOCATE_DEVNODE_NORMAL;
    DEVINST inst = 0;
    if (CM_Locate_DevNodeW(&inst, const_cast<WCHAR*>(widePath.c_str()), locateFlags) == CR_SUCCESS && inst != 0) {
        return QueryDevInstIdUtf8(inst);
    }
    return {};
}

std::string ResolvePhysicalDeviceRootInstanceId(const std::string& instanceId, bool includePhantomNodes) {
    if (instanceId.empty()) return {};
    const std::wstring wideId = Utf8ToWide(instanceId);
    if (wideId.empty()) return {};

    const ULONG locateFlags = includePhantomNodes ? CM_LOCATE_DEVNODE_PHANTOM : CM_LOCATE_DEVNODE_NORMAL;
    DEVINST seedInst = 0;
    if (CM_Locate_DevNodeW(&seedInst, const_cast<WCHAR*>(wideId.c_str()), locateFlags) != CR_SUCCESS || seedInst == 0) {
        return {};
    }
    const DEVINST rootInst = FindPhysicalDeviceRootDevInst(seedInst);
    return QueryDevInstIdUtf8(rootInst);
}

std::unordered_map<std::string, std::vector<DEVINST>> IndexSystemPnpNodesByContainer(
    const std::unordered_set<std::string>& targetContainers,
    bool includePhantomNodes) {
    std::unordered_map<std::string, std::vector<DEVINST>> indexed;
    std::unordered_set<std::string> validTargets;
    for (const auto& cid : targetContainers) {
        if (IsUsableDeviceContainerId(cid)) {
            validTargets.insert(cid);
        }
    }
    if (validTargets.empty()) {
        return indexed;
    }

    const ULONG idFilter = includePhantomNodes ? CM_GETIDLIST_FILTER_NONE : CM_GETIDLIST_FILTER_PRESENT;
    ULONG listSize = 0;
    if (CM_Get_Device_ID_List_SizeW(&listSize, nullptr, idFilter) != CR_SUCCESS || listSize == 0) {
        return indexed;
    }
    std::vector<WCHAR> idList(listSize, L'\0');
    if (CM_Get_Device_ID_ListW(nullptr, idList.data(), listSize, idFilter) != CR_SUCCESS) {
        return indexed;
    }

    const ULONG locateFlags = includePhantomNodes ? CM_LOCATE_DEVNODE_PHANTOM : CM_LOCATE_DEVNODE_NORMAL;
    for (const WCHAR* p = idList.data(); *p; p += wcslen(p) + 1) {
        DEVINST inst = 0;
        if (CM_Locate_DevNodeW(&inst, const_cast<WCHAR*>(p), locateFlags) != CR_SUCCESS) {
            continue;
        }
        GUID nodeCid = GUID_NULL;
        if (!ReadDevNodeGuid(inst, DEVPKEY_Device_ContainerId, nodeCid)) {
            continue;
        }
        const std::string cidStr = DeviceFilter::FormatCompactGuid(nodeCid);
        if (!cidStr.empty() && validTargets.count(cidStr) > 0) {
            indexed[cidStr].push_back(inst);
        }
    }
    return indexed;
}

std::vector<DevNodeDump> CollectContainerPnpTree(
    const std::vector<DEVINST>& containerDevInsts,
    const std::vector<std::string>& seedInstanceIds,
    bool expandSubtreeFromDeviceRoot,
    bool includePhantomNodes) {
    std::vector<DevNodeDump> nodes;
    std::unordered_map<std::string, size_t> indexByUpperId;

    auto addNode = [&](DEVINST inst, bool inContainer) -> size_t {
        DevNodeDump inspected = InspectDevNode(inst, inContainer);
        if (inspected.instanceId.empty()) return static_cast<size_t>(-1);
        const std::string key = ToUpperAscii(inspected.instanceId);
        const auto existing = indexByUpperId.find(key);
        if (existing != indexByUpperId.end()) {
            if (inContainer) nodes[existing->second].inContainer = true;
            return existing->second;
        }
        const size_t newIdx = nodes.size();
        indexByUpperId.emplace(key, newIdx);
        nodes.push_back(std::move(inspected));
        return newIdx;
    };

    const ULONG locateFlags = includePhantomNodes ? CM_LOCATE_DEVNODE_PHANTOM : CM_LOCATE_DEVNODE_NORMAL;
    std::vector<DEVINST> seedInsts;
    seedInsts.reserve(containerDevInsts.size() + seedInstanceIds.size() * 2);

    if (expandSubtreeFromDeviceRoot) {
        // 对于共享基础计算机 ContainerId 的内嵌手柄，仅从物理外设根节点向下有限枚举其子树，避免吞并整机设备树
        constexpr int kMaxSubtreeDepth = 8;
        constexpr size_t kMaxSubtreeNodesPerRoot = 64;
        std::unordered_set<DEVINST> visitedSubtree;
        for (const auto& seedId : seedInstanceIds) {
            if (seedId.empty()) continue;
            const std::wstring wId = Utf8ToWide(seedId);
            DEVINST seedInst = 0;
            if (CM_Locate_DevNodeW(&seedInst, const_cast<WCHAR*>(wId.c_str()), locateFlags) != CR_SUCCESS || seedInst == 0) {
                continue;
            }
            addNode(seedInst, true);
            seedInsts.push_back(seedInst);

            const DEVINST rootInst = FindPhysicalDeviceRootDevInst(seedInst);
            if (rootInst == 0) continue;
            addNode(rootInst, true);
            seedInsts.push_back(rootInst);

            std::queue<std::pair<DEVINST, int>> bfs;
            if (visitedSubtree.insert(rootInst).second) {
                bfs.push({ rootInst, 0 });
            }
            size_t countForRoot = 1;
            while (!bfs.empty() && countForRoot < kMaxSubtreeNodesPerRoot) {
                const auto [currInst, depth] = bfs.front();
                bfs.pop();
                if (depth >= kMaxSubtreeDepth) continue;

                DEVINST child = 0;
                if (CM_Get_Child(&child, currInst, 0) != CR_SUCCESS) continue;
                while (child != 0 && countForRoot < kMaxSubtreeNodesPerRoot) {
                    if (visitedSubtree.insert(child).second) {
                        if (includePhantomNodes || IsDevInstPresent(child)) {
                            addNode(child, true);
                            ++countForRoot;
                            bfs.push({ child, depth + 1 });
                        }
                    }
                    DEVINST sibling = 0;
                    if (CM_Get_Sibling(&sibling, child, 0) != CR_SUCCESS) {
                        break;
                    }
                    child = sibling;
                }
            }
        }
    } else {
        for (DEVINST inst : containerDevInsts) {
            addNode(inst, true);
            seedInsts.push_back(inst);
        }

        for (const auto& seedId : seedInstanceIds) {
            if (seedId.empty()) continue;
            const std::wstring wId = Utf8ToWide(seedId);
            DEVINST inst = 0;
            if (CM_Locate_DevNodeW(&inst, const_cast<WCHAR*>(wId.c_str()), locateFlags) == CR_SUCCESS) {
                addNode(inst, true);
                seedInsts.push_back(inst);
            }
        }
    }

    // 向上回溯祖先链（不含虚设节点 HTREE\ROOT\0），保留 USB Hub / xHCI 控制器 / 蓝牙总线拓扑
    for (DEVINST startInst : seedInsts) {
        DEVINST current = startInst;
        for (int hop = 0; hop < 16; ++hop) {
            DEVINST parent = 0;
            if (CM_Get_Parent(&parent, current, 0) != CR_SUCCESS || parent == 0) {
                break;
            }
            const std::string parentIdUpper = ToUpperAscii(QueryDevInstIdUtf8(parent));
            if (parentIdUpper.rfind("HTREE\\ROOT\\", 0) == 0) {
                break;
            }
            addNode(parent, false);
            current = parent;
        }
    }

    return nodes;
}

UsbInfoDump ProbeUsbHardwareInfo(const std::vector<DevNodeDump>& pnpNodes, const std::string& transport) {
    UsbInfoDump info;
    if (transport != "USB") {
        info.available = false;
        info.reason = "non_usb_transport";
        return info;
    }

    const DevNodeDump* targetUsbNode = nullptr;
    for (const auto& n : pnpNodes) {
        if (!n.inContainer || !n.isPresent) continue;
        const std::string upperId = ToUpperAscii(n.instanceId);
        const std::string upperEnum = ToUpperAscii(n.enumerator);
        if (upperEnum == "USB" && upperId.rfind("USB\\VID_", 0) == 0 && upperId.find("&MI_") == std::string::npos) {
            targetUsbNode = &n;
            break;
        }
    }
    if (!targetUsbNode) {
        for (const auto& n : pnpNodes) {
            if (!n.inContainer || !n.isPresent) continue;
            if (ToUpperAscii(n.enumerator) == "USB") {
                targetUsbNode = &n;
                break;
            }
        }
    }

    if (!targetUsbNode) {
        info.available = false;
        info.reason = "usb_devnode_not_found";
        return info;
    }
    if (!targetUsbNode->hasDeviceAddress || targetUsbNode->deviceAddress == 0) {
        info.available = false;
        info.reason = "usb_port_address_unavailable";
        return info;
    }

    info.usbDeviceInstanceId = targetUsbNode->instanceId;
    info.portNumber = targetUsbNode->deviceAddress;

    DEVINST parentHubInst = 0;
    if (CM_Get_Parent(&parentHubInst, targetUsbNode->devInst, 0) != CR_SUCCESS || parentHubInst == 0) {
        info.available = false;
        info.reason = "usb_parent_hub_not_found";
        return info;
    }

    WCHAR hubIdW[MAX_DEVICE_ID_LEN]{};
    if (CM_Get_Device_IDW(parentHubInst, hubIdW, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS || hubIdW[0] == L'\0') {
        info.available = false;
        info.reason = "usb_hub_id_unavailable";
        return info;
    }
    info.hubInstanceId = WideToUtf8(hubIdW);

    ULONG ifaceListLen = 0;
    if (CM_Get_Device_Interface_List_SizeW(
            &ifaceListLen, const_cast<LPGUID>(&kGuidDevInterfaceUsbHub),
            hubIdW, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || ifaceListLen == 0) {
        info.available = false;
        info.reason = "usb_hub_interface_unavailable";
        return info;
    }

    std::vector<WCHAR> ifaceList(ifaceListLen, L'\0');
    if (CM_Get_Device_Interface_ListW(
            const_cast<LPGUID>(&kGuidDevInterfaceUsbHub),
            hubIdW, ifaceList.data(), ifaceListLen,
            CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || ifaceList[0] == L'\0') {
        info.available = false;
        info.reason = "usb_hub_interface_empty";
        return info;
    }

    ScopedHandle hHub(CreateFileW(
        ifaceList.data(), GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, 0, nullptr));
    if (!hHub.valid()) {
        hHub.handle = CreateFileW(
            ifaceList.data(), 0, FILE_SHARE_WRITE | FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, 0, nullptr);
    }
    if (!hHub.valid()) {
        info.available = false;
        info.reason = "usb_hub_open_failed: " + FormatWin32Error(GetLastError());
        return info;
    }

    constexpr size_t kMaxPipes = 32;
    const size_t bufSize = sizeof(USB_NODE_CONNECTION_INFORMATION_EX) + kMaxPipes * sizeof(USB_PIPE_INFO);
    std::vector<uint8_t> ioctlBuf(bufSize, 0);
    auto* connInfo = reinterpret_cast<PUSB_NODE_CONNECTION_INFORMATION_EX>(ioctlBuf.data());
    connInfo->ConnectionIndex = info.portNumber;

    DWORD bytesReturned = 0;
    if (!DeviceIoControl(
            hHub.handle,
            IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX,
            connInfo, static_cast<DWORD>(bufSize),
            connInfo, static_cast<DWORD>(bufSize),
            &bytesReturned, nullptr)) {
        info.available = false;
        info.reason = "ioctl_connection_info_failed: " + FormatWin32Error(GetLastError());
        return info;
    }

    constexpr size_t kPipeListOffset = offsetof(USB_NODE_CONNECTION_INFORMATION_EX, PipeList);
    if (bytesReturned < kPipeListOffset) {
        info.available = false;
        info.reason = "ioctl_short_response";
        return info;
    }

    info.available = true;
    info.reason = "ok";
    info.deviceAddress = connInfo->DeviceAddress;
    info.speedRaw = connInfo->Speed;
    info.speedName = DecodeUsbSpeed(connInfo->Speed);
    info.bcdUsb = connInfo->DeviceDescriptor.bcdUSB;
    info.bcdUsbStr = FormatBcdVersion(connInfo->DeviceDescriptor.bcdUSB);
    info.bcdDevice = connInfo->DeviceDescriptor.bcdDevice;
    info.bcdDeviceStr = FormatBcdVersion(connInfo->DeviceDescriptor.bcdDevice);
    info.deviceClass = connInfo->DeviceDescriptor.bDeviceClass;
    info.deviceSubClass = connInfo->DeviceDescriptor.bDeviceSubClass;
    info.deviceProtocol = connInfo->DeviceDescriptor.bDeviceProtocol;
    info.maxPacketSize0 = connInfo->DeviceDescriptor.bMaxPacketSize0;
    info.numConfigurations = connInfo->DeviceDescriptor.bNumConfigurations;
    info.currentConfigurationValue = connInfo->CurrentConfigurationValue;
    info.connectionStatus = static_cast<uint32_t>(connInfo->ConnectionStatus);
    info.connectionStatusName = DecodeUsbConnectionStatus(connInfo->ConnectionStatus);
    info.isHub = connInfo->DeviceIsHub != 0;

    if (connInfo->ConnectionStatus == DeviceConnected) {
        const size_t maxPipesInBuffer = (static_cast<size_t>(bytesReturned) - kPipeListOffset) / sizeof(USB_PIPE_INFO);
        const size_t pipeCount = std::min<size_t>({
            static_cast<size_t>(connInfo->NumberOfOpenPipes),
            kMaxPipes,
            maxPipesInBuffer,
        });
        info.endpoints.reserve(pipeCount);
        for (size_t i = 0; i < pipeCount; ++i) {
            const auto& ep = connInfo->PipeList[i].EndpointDescriptor;
            UsbEndpointDump epDump;
            epDump.endpointAddress = ep.bEndpointAddress;
            epDump.direction = (ep.bEndpointAddress & 0x80u) ? "IN" : "OUT";
            epDump.transferTypeRaw = ep.bmAttributes & 0x03u;
            epDump.transferType = DecodeUsbTransferType(ep.bmAttributes);
            epDump.maxPacketSize = ep.wMaxPacketSize & 0x07FFu;
            epDump.bInterval = ep.bInterval;
            const auto est = ComputeUsbPollingInterval(connInfo->Speed, epDump.transferTypeRaw, ep.bInterval);
            epDump.pollingIntervalMs = est.intervalMs;
            epDump.nominalPollingRateHz = est.nominalHz;
            info.endpoints.push_back(std::move(epDump));
        }
    }

    return info;
}

void BuildProtocolCapabilitiesFromNodes(
    PhysicalDeviceDump& dev,
    const HidInterfaceDump* primaryHid) {
    DeviceFilter::DeviceProtocolCapabilities caps;
    caps.containerId = dev.containerId;

    for (const auto& cm : dev.cmDevices) {
        if (!cm.protocol.empty()) {
            caps.activeProtocol = cm.protocol;
            break;
        }
    }

    for (const auto& node : dev.pnpNodes) {
        if (!node.inContainer || !node.isPresent) continue;
        std::vector<std::string> filters = node.upperFilters;
        filters.insert(filters.end(), node.lowerFilters.begin(), node.lowerFilters.end());
        DeviceFilter::ClassifyDriverNodeProtocols(
            node.service,
            node.className,
            node.hardwareIds,
            node.compatibleIds,
            caps.driverProtocols,
            filters);

        if (!node.service.empty() || !node.className.empty()) {
            const std::string desc = !node.friendlyName.empty() ? node.friendlyName : node.deviceDesc;
            caps.driverNodes.push_back(DeviceFilter::DetectedDriverNode{ node.service, node.className, desc });
        }
    }

    const bool hasHidDriver = std::find(caps.driverProtocols.begin(), caps.driverProtocols.end(), "hid") != caps.driverProtocols.end();
    const bool hasHidPath = !dev.hidInterfaces.empty() || hasHidDriver;
    DeviceFilter::ClassifyHidPrivateProtocol(
        dev.vendorId,
        dev.productId,
        primaryHid ? primaryHid->inputReportByteLength : 0,
        primaryHid ? primaryHid->outputReportByteLength : 0,
        primaryHid ? primaryHid->featureReportByteLength : 0,
        hasHidPath,
        caps.hidProtocol,
        caps.hidProtocolReason);

    bool supportsXInput = !dev.xinputSlots.empty();
    for (const auto& cm : dev.cmDevices) {
        if (cm.supportsXInput) {
            supportsXInput = true;
            break;
        }
    }

    if (supportsXInput) AddUniqueTokenLocal(caps.apiSupport, "xinput");
    if (!dev.gameInputDevices.empty()) AddUniqueTokenLocal(caps.apiSupport, "gameinput");
    if (hasHidPath) AddUniqueTokenLocal(caps.apiSupport, "rawinput_hid");
    if (!dev.directInputDevices.empty()) AddUniqueTokenLocal(caps.apiSupport, "directinput");
    if (!dev.steamInputDevices.empty()) AddUniqueTokenLocal(caps.apiSupport, "steaminput");

    dev.protocolCapabilities = std::move(caps);
}

void BuildDeviceDiagnosticHints(PhysicalDeviceDump& dev) {
    if (dev.usbInfo.available) {
        for (const auto& ep : dev.usbInfo.endpoints) {
            if (ep.direction == "IN" && ep.transferType == "Interrupt" && ep.nominalPollingRateHz > 0.0) {
                char hzBuf[32]{}, msBuf[32]{};
                std::snprintf(hzBuf, sizeof(hzBuf), "%.0f", ep.nominalPollingRateHz);
                std::snprintf(msBuf, sizeof(msBuf), "%.3f", ep.pollingIntervalMs);
                DiagnosticHintDump hint;
                hint.severity = "info";
                hint.code = "usb_polling_endpoint";
                hint.params["endpoint"] = FormatHex(ep.endpointAddress, 2);
                hint.params["bInterval"] = std::to_string(ep.bInterval);
                hint.params["intervalMs"] = msBuf;
                hint.params["nominalHz"] = hzBuf;
                dev.diagnostics.push_back(std::move(hint));
                break;
            }
        }
    }

    for (const auto& di : dev.directInputDevices) {
        if (di.isXInputIG) {
            DiagnosticHintDump hint;
            hint.severity = "warn";
            hint.code = "dinput_ig_combined_triggers";
            hint.params["instanceName"] = di.instanceName.empty() ? di.productName : di.instanceName;
            dev.diagnostics.push_back(std::move(hint));
            break;
        }
    }

    for (const auto& hid : dev.hidInterfaces) {
        if (hid.isGamepadClass && hid.queryOpenOk && !hid.readAccessOk) {
            DiagnosticHintDump hint;
            hint.severity = "warn";
            hint.code = "hid_read_locked";
            hint.params["error"] = hid.readAccessError;
            hint.params["usage"] = hid.usagePageName + " / " + hid.usageName;
            dev.diagnostics.push_back(std::move(hint));
            break;
        }
    }

    for (const auto& drv : dev.notableDrivers) {
        if (drv.category == "filter" || drv.category == "virtual_bus" || drv.category == "custom_usb") {
            DiagnosticHintDump hint;
            hint.severity = (drv.driver == "HidHide" || drv.category == "custom_usb") ? "warn" : "info";
            hint.code = "filter_driver_present";
            hint.params["driver"] = drv.driver;
            hint.params["category"] = drv.category;
            dev.diagnostics.push_back(std::move(hint));
        }
    }

    for (const auto& node : dev.pnpNodes) {
        if (node.inContainer && node.problemCode != 0) {
            DiagnosticHintDump hint;
            hint.severity = "error";
            hint.code = "pnp_node_problem";
            hint.params["instanceId"] = node.instanceId;
            hint.params["problemCode"] = std::to_string(node.problemCode);
            hint.params["problemName"] = node.problemName;
            dev.diagnostics.push_back(std::move(hint));
        }
    }

    if (!dev.blockedRecords.empty()) {
        DiagnosticHintDump hint;
        hint.severity = "warn";
        hint.code = "blocked_by_filter";
        hint.params["reason"] = dev.blockedRecords.front().blockReason;
        hint.params["ruleId"] = dev.blockedRecords.front().matchedRuleId;
        dev.diagnostics.push_back(std::move(hint));
    }

    int vendorHidCount = 0;
    for (const auto& hid : dev.hidInterfaces) {
        if (hid.usagePage >= 0xFF00) ++vendorHidCount;
    }
    if (vendorHidCount > 0) {
        DiagnosticHintDump hint;
        hint.severity = "info";
        hint.code = "vendor_hid_interfaces";
        hint.params["count"] = std::to_string(vendorHidCount);
        dev.diagnostics.push_back(std::move(hint));
    }
}

} // namespace DeviceDump
