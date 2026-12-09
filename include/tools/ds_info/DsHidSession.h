#pragma once
#define NOMINMAX
#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct DiscoveredDsDevice {
    std::wstring devicePathW;
    std::string displayName;
    uint16_t vendorId = 0x054C;
    uint16_t productId = 0x0CE6;
    bool isEdge = false;
    bool isBluetooth = false;
};

// 封装 DualSense / DualSense Edge 的 Win32 HID Feature Report 同步会话（工作线程专用）
class DsHidSession {
public:
    DsHidSession() = default;
    ~DsHidSession();

    DsHidSession(const DsHidSession&) = delete;
    DsHidSession& operator=(const DsHidSession&) = delete;

    // 自动查找目标 DualSense 设备（优先 GamepadManager，失败时使用 SetupAPI 物理枚举兜底）
    static bool DiscoverDevice(const std::string& requestedDeviceId, DiscoveredDsDevice& outDevice);

    bool Open(DiscoveredDsDevice& device);
    void Close();
    bool IsOpen() const { return m_hDev != INVALID_HANDLE_VALUE; }

    bool GetFeature(uint8_t reportId, std::vector<uint8_t>& outBuf) const;
    bool SetFeature(uint8_t reportId, const uint8_t* payload, size_t payloadLen) const;
    bool SendTestCommand(uint8_t deviceId, uint8_t actionId, size_t resultLength, std::vector<uint8_t>& outData) const;
    bool ReadPagedTestBlock(uint8_t deviceId, uint8_t actionId, size_t maxPages, std::vector<uint8_t>& outData) const;

private:
    bool PollTestResponse(uint8_t deviceId, uint8_t actionId, std::vector<uint8_t>& report, uint8_t& outStatus) const;

    HANDLE m_hDev = INVALID_HANDLE_VALUE;
    bool m_isBluetooth = false;
    size_t m_featureLen = 64;
};
