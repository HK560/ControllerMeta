#include "tools/ds_info/DsHidSession.h"
#include "tools/ds_info/DsInfoProtocolParser.h"

#include <hidsdi.h>
#include <hidpi.h>
#include <setupapi.h>
#pragma comment(lib, "hid.lib")
#pragma comment(lib, "setupapi.lib")

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cwctype>
#include <memory>

#include "GamepadHID.h"
#include "GamepadManager.h"

extern GamepadManager g_gamepadManager;

namespace {

constexpr uint16_t kSonyVendorId = 0x054C;
constexpr uint16_t kDualSensePid = 0x0CE6;
constexpr uint16_t kDualSenseEdgePid = 0x0DF2;
constexpr uint16_t kUsagePageGenericDesktop = 0x0001;
constexpr uint16_t kUsageGamepad = 0x0005;

constexpr uint8_t kTestStatusComplete = 2;
constexpr uint8_t kTestStatusComplete2 = 3;
constexpr int kTestCommandTimeoutMs = 900;

bool IsBluetoothPath(const std::wstring& path) {
    std::wstring lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return lower.find(L"bthenum") != std::wstring::npos ||
           lower.find(L"{00001124-0000-1000-8000-00805f9b34fb}") != std::wstring::npos;
}

bool TryExtractFromGamepadHid(const std::shared_ptr<GamepadHID>& hid, DiscoveredDsDevice& outDev) {
    if (!hid) return false;
    const std::string layout = hid->GetLayoutType();
    if (layout != "ds5" && layout != "dse") return false;

    outDev.devicePathW = hid->GetDevicePathW();
    outDev.displayName = hid->GetName();
    outDev.isEdge = (layout == "dse");
    outDev.vendorId = kSonyVendorId;
    outDev.productId = outDev.isEdge ? kDualSenseEdgePid : kDualSensePid;
    outDev.isBluetooth = IsBluetoothPath(outDev.devicePathW);
    return !outDev.devicePathW.empty();
}

bool EnumerateViaSetupApi(DiscoveredDsDevice& outDev) {
    GUID hidGuid{};
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE) {
        return false;
    }

    SP_DEVICE_INTERFACE_DATA ifaceData{};
    ifaceData.cbSize = sizeof(ifaceData);

    bool found = false;
    for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, idx, &ifaceData); ++idx) {
        DWORD requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, nullptr, 0, &requiredSize, nullptr);
        if (requiredSize == 0) continue;

        std::vector<uint8_t> detailBuf(requiredSize, 0);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detailBuf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &ifaceData, detail, requiredSize, nullptr, nullptr)) {
            continue;
        }

        HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;

        HIDD_ATTRIBUTES attrs{};
        attrs.Size = sizeof(attrs);
        bool matched = false;
        if (HidD_GetAttributes(h, &attrs) &&
            attrs.VendorID == kSonyVendorId &&
            (attrs.ProductID == kDualSensePid || attrs.ProductID == kDualSenseEdgePid)) {
            PHIDP_PREPARSED_DATA ppd = nullptr;
            if (HidD_GetPreparsedData(h, &ppd) && ppd) {
                HIDP_CAPS caps{};
                if (HidP_GetCaps(ppd, &caps) == HIDP_STATUS_SUCCESS &&
                    caps.UsagePage == kUsagePageGenericDesktop &&
                    caps.Usage == kUsageGamepad &&
                    caps.FeatureReportByteLength > 0) {
                    outDev.devicePathW = detail->DevicePath;
                    outDev.vendorId = attrs.VendorID;
                    outDev.productId = attrs.ProductID;
                    outDev.isEdge = (attrs.ProductID == kDualSenseEdgePid);
                    outDev.isBluetooth = IsBluetoothPath(outDev.devicePathW);
                    outDev.displayName = outDev.isEdge ? "DualSense Edge" : "DualSense";
                    matched = true;
                }
                HidD_FreePreparsedData(ppd);
            }
        }
        CloseHandle(h);
        if (matched) {
            found = true;
            break;
        }
    }

    SetupDiDestroyDeviceInfoList(devInfo);
    return found;
}

} // namespace

DsHidSession::~DsHidSession() {
    Close();
}

bool DsHidSession::DiscoverDevice(const std::string& requestedDeviceId, DiscoveredDsDevice& outDevice) {
    auto devices = g_gamepadManager.GetAllDevices();
    if (!requestedDeviceId.empty()) {
        for (const auto& dev : devices) {
            if (dev && dev->GetProtocol() == GamepadProtocol::HID && dev->GetDevicePath() == requestedDeviceId) {
                if (TryExtractFromGamepadHid(std::dynamic_pointer_cast<GamepadHID>(dev), outDevice)) {
                    return true;
                }
            }
        }
    }

    if (auto active = g_gamepadManager.GetActiveDevice()) {
        if (active->GetProtocol() == GamepadProtocol::HID &&
            TryExtractFromGamepadHid(std::dynamic_pointer_cast<GamepadHID>(active), outDevice)) {
            return true;
        }
    }

    for (const auto& dev : devices) {
        if (dev && dev->GetProtocol() == GamepadProtocol::HID &&
            TryExtractFromGamepadHid(std::dynamic_pointer_cast<GamepadHID>(dev), outDevice)) {
            return true;
        }
    }

    return EnumerateViaSetupApi(outDevice);
}

bool DsHidSession::Open(DiscoveredDsDevice& device) {
    Close();
    m_hDev = CreateFileW(
        device.devicePathW.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);
    if (m_hDev == INVALID_HANDLE_VALUE) {
        m_hDev = CreateFileW(
            device.devicePathW.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);
    }
    if (m_hDev == INVALID_HANDLE_VALUE) {
        return false;
    }

    m_isBluetooth = device.isBluetooth;
    m_featureLen = 64;

    HIDD_ATTRIBUTES attrs{};
    attrs.Size = sizeof(attrs);
    if (HidD_GetAttributes(m_hDev, &attrs)) {
        device.vendorId = attrs.VendorID;
        device.productId = attrs.ProductID;
        device.isEdge = (attrs.ProductID == kDualSenseEdgePid);
    }

    PHIDP_PREPARSED_DATA ppd = nullptr;
    if (HidD_GetPreparsedData(m_hDev, &ppd) && ppd) {
        HIDP_CAPS caps{};
        if (HidP_GetCaps(ppd, &caps) == HIDP_STATUS_SUCCESS && caps.FeatureReportByteLength >= 16) {
            m_featureLen = caps.FeatureReportByteLength;
        }
        HidD_FreePreparsedData(ppd);
    }
    return true;
}

void DsHidSession::Close() {
    if (m_hDev != INVALID_HANDLE_VALUE) {
        CloseHandle(m_hDev);
        m_hDev = INVALID_HANDLE_VALUE;
    }
}

bool DsHidSession::GetFeature(uint8_t reportId, std::vector<uint8_t>& outBuf) const {
    if (m_hDev == INVALID_HANDLE_VALUE || m_featureLen < 2) {
        return false;
    }
    outBuf.assign(m_featureLen, 0);
    outBuf[0] = reportId;
    return HidD_GetFeature(m_hDev, outBuf.data(), static_cast<ULONG>(outBuf.size())) != FALSE;
}

bool DsHidSession::SetFeature(uint8_t reportId, const uint8_t* payload, size_t payloadLen) const {
    if (m_hDev == INVALID_HANDLE_VALUE || m_featureLen < 2) {
        return false;
    }
    std::vector<uint8_t> buf(m_featureLen, 0);
    buf[0] = reportId;
    const size_t maxPayload = m_featureLen - 1;
    const size_t copyLen = std::min(payloadLen, maxPayload);
    if (payload && copyLen > 0) {
        std::memcpy(buf.data() + 1, payload, copyLen);
    }
    if (m_isBluetooth && maxPayload >= 4) {
        DsInfoParser::FillBluetoothFeatureChecksum(reportId, buf.data() + 1, maxPayload);
    }
    return HidD_SetFeature(m_hDev, buf.data(), static_cast<ULONG>(buf.size())) != FALSE;
}

bool DsHidSession::SendTestCommand(uint8_t deviceId, uint8_t actionId, size_t resultLength, std::vector<uint8_t>& outData) const {
    const uint8_t cmd[2] = { deviceId, actionId };
    if (!SetFeature(0x80, cmd, sizeof(cmd))) {
        return false;
    }

    outData.assign(resultLength, 0);
    size_t pageIdx = 0;
    std::vector<uint8_t> report;

    while (true) {
        uint8_t status = 0;
        if (!PollTestResponse(deviceId, actionId, report, status) || report.size() < 60) {
            return false;
        }

        const size_t offset = pageIdx * 56;
        if (offset < resultLength) {
            const size_t remain = std::min<size_t>(56, resultLength - offset);
            std::memcpy(outData.data() + offset, report.data() + 4, remain);
        }

        if (status == kTestStatusComplete) {
            return true;
        }
        ++pageIdx;
        if (pageIdx * 56 >= resultLength + 56) {
            return true;
        }
    }
}

bool DsHidSession::ReadPagedTestBlock(uint8_t deviceId, uint8_t actionId, size_t maxPages, std::vector<uint8_t>& outData) const {
    const uint8_t cmd[2] = { deviceId, actionId };
    if (!SetFeature(0x80, cmd, sizeof(cmd))) {
        return false;
    }

    constexpr size_t kPageSize = 56;
    outData.assign(maxPages * kPageSize, 0);
    size_t page = 0;
    bool received = false;
    std::vector<uint8_t> report;

    const size_t maxAttempts = maxPages * 4 + 8;
    for (size_t attempt = 0; attempt < maxAttempts && page < maxPages; ++attempt) {
        if (!GetFeature(0x81, report) || report.size() < 60) {
            break;
        }
        const bool matched = (report[0] == 0x81 && report[1] == deviceId && report[2] == actionId);
        if (matched) {
            const uint8_t status = report[3];
            if (status == kTestStatusComplete || status == kTestStatusComplete2) {
                std::memcpy(outData.data() + page * kPageSize, report.data() + 4, kPageSize);
                ++page;
                received = true;
                if (status == kTestStatusComplete) {
                    break;
                }
            }
        } else if (received) {
            break;
        }
        Sleep(10);
    }
    return received;
}

bool DsHidSession::PollTestResponse(uint8_t deviceId, uint8_t actionId, std::vector<uint8_t>& report, uint8_t& outStatus) const {
    const auto start = std::chrono::steady_clock::now();
    while (true) {
        if (!GetFeature(0x81, report)) {
            return false;
        }
        if (report.size() >= 4 && report[0] == 0x81 && report[1] == deviceId && report[2] == actionId) {
            const uint8_t status = report[3];
            if (status == kTestStatusComplete || status == kTestStatusComplete2) {
                outStatus = status;
                return true;
            }
        }
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (elapsedMs >= kTestCommandTimeoutMs) {
            return false;
        }
        Sleep(10);
    }
}
