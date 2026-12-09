#pragma once
#include "AdaptiveTrigger.h"
#include "IHidProtocolHandler.h"
#include "GamepadHID.h"
#include <cstddef>

// HidProtocolDS5：Sony DualSense (PS5) / DualSense Edge 协议处理器
// 支持 USB 0x01（64 字节）、蓝牙精简 0x01（10 字节）与扩展 0x31（78 字节）、IMU、触摸板、电量、震动与灯光控制
// VID: 0x054C，PID: 0x0CE6 (DualSense) / 0x0DF2 (DualSense Edge)
// 参考：https://github.com/nondebug/dualsense

class HidProtocolDS5 : public IHidProtocolHandler {
public:
    explicit HidProtocolDS5(bool isEdge = false) : m_isDualSenseEdge(isEdge) {}

    std::string GetProtocolName() const override { return m_isDualSenseEdge ? "DualSense Edge" : "DualSense"; }
    std::string GetLayoutType() const override { return m_isDualSenseEdge ? "dse" : "ds5"; }

    void BuildProfile(ControllerProfile& profile,
                      const std::string& driverFriendlyName) override;

    void ConfigureHidCaps(const HIDP_CAPS& caps) override;
    void OnInitialize(const std::wstring& devicePath,
                      HANDLE& writeHandle) override;

    bool ParseReport(const BYTE* report, DWORD size,
                     HidParseResult& result) override;

    bool HasIMU() const override { return true; }
    bool HasRumble() const override { return true; }
    void ParseIMU(const BYTE* report, DWORD size, uint64_t ts,
                  std::deque<IMUSample>& imuBuffer,
                  size_t maxSamples) override;

    bool SetVibration(float leftMotor, float rightMotor,
                      HANDLE writeHandle) override;
    bool SetLightBar(uint8_t r, uint8_t g, uint8_t b,
                     HANDLE writeHandle) override;
    bool SetPlayerLED(uint8_t mask,
                      HANDLE writeHandle) override;

    bool HasAdaptiveTriggers() const override { return true; }
    bool SetAdaptiveTrigger(bool isRight, const AdaptiveTriggerEffect& effect,
                            HANDLE writeHandle) override;

private:
    enum class ConnType { Unknown, USB, BluetoothSimple, BluetoothExtended };
    ConnType m_connType = ConnType::Unknown;
    uint8_t m_btOutputSeq = 0; // 蓝牙输出报告序号计数器 (0-15)
    size_t m_usbOutputReportBytes = 48; // DualSense Edge 通常需要 64 字节 USB 写入
    bool m_isDualSenseEdge = false;
    bool m_useVibrationV2 = false;
    HANDLE m_writeHandle = INVALID_HANDLE_VALUE;
    uint64_t m_lastBtRetryTick = 0;

    // 待合并发送的输出状态
    uint8_t m_lightR = 0, m_lightG = 0, m_lightB = 0;
    uint8_t m_playerLEDs = 0;
    float m_lastLeftMotor = 0.0f;
    float m_lastRightMotor = 0.0f;
    AdaptiveTriggerEffect m_triggerL;
    AdaptiveTriggerEffect m_triggerR;
    bool m_hasTriggerL = false;
    bool m_hasTriggerR = false;

    // 发送合并后的统一输出报告（USB 0x02 或蓝牙 0x31）
    bool SendOutputReport(HANDLE writeHandle,
                          float leftMotor, float rightMotor);
    void ResetRuntimeState();
    void DetectConnectionType(const std::wstring& devicePath);
    void BuildCommonOutputPayload(uint8_t (&common)[47], float leftMotor, float rightMotor) const;
    size_t GetUsbOutputReportSize() const;
    bool WritePreparedReport(HANDLE writeHandle, size_t reportSize);

    uint8_t m_outputBuffer[128] = { 0 };

    // 蓝牙输出报告所需 CRC32 校验
    static uint32_t CalcCRC32(const uint8_t* data, size_t len);
};
