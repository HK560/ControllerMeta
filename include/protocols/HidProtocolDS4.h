#pragma once
#include "IHidProtocolHandler.h"
#include "GamepadHID.h"

// ═══════════════════════════════════════════════════════════════
// HidProtocolDS4 — Sony DualShock 4 (PS4) handler
// ═══════════════════════════════════════════════════════════════
// Handles full raw report parsing (bypasses generic HidP_* path):
//   - USB  Report ID 0x01 (64 bytes): sticks, triggers, buttons, D-pad,
//     touchpad, battery, IMU
//   - BT   Report ID 0x11 (79 bytes): same data with +3 byte header offset
//   - IMU parsing (gyro X,Y,Z order per psdevwiki; range ±2000 °/s / 16.4)
//   - Vibration via Output Report 0x05 (USB) / 0x11 (BT, with CRC-32)
//
// VID: 0x054C  PID: 0x05C4 (original), 0x09CC (v2), 0x0BA0 (USB Receiver)

class HidProtocolDS4 : public IHidProtocolHandler {
public:
    std::string GetProtocolName() const override { return "DualShock 4"; }
    std::string GetLayoutType() const override { return "ds4"; }

    void BuildProfile(ControllerProfile& profile,
                      const std::string& driverFriendlyName) override;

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

private:
    enum class ConnType { Unknown, USB, Bluetooth };
    ConnType m_connType = ConnType::Unknown;

    // Async I/O for vibration
    OVERLAPPED m_ov = { 0 };
    uint8_t m_outputBuffer[128] = { 0 };
    bool m_writePending = false;

    // CRC-32 for Bluetooth output reports (poly 0xEDB88320)
    static uint32_t CalcCRC32(const uint8_t* data, size_t len);
};
