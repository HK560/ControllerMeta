#pragma once
#include "IHidProtocolHandler.h"
#include "GamepadHID.h"  // ControllerProfile, IMUSample, AxisRole, etc.
#include <array>

// ═══════════════════════════════════════════════════════════════
// HidProtocolSwitchPro — Nintendo Switch Pro Controller handler
// ═══════════════════════════════════════════════════════════════
// Handles:
//   - USB handshake sequence (0x80 commands)
//   - Report 0x3F parsing (simple mode, before init or BT simple)
//   - Report 0x30 parsing (full mode, after USB init)
//   - IMU parsing (3 samples per 0x30 report)
//   - HD Rumble output
//
// VID: 0x057E  
// PID: 0x2009 (Pro), 0x2006 (Joy-Con L), 0x2007 (Joy-Con R)

class HidProtocolSwitchPro : public IHidProtocolHandler {
public:
    std::string GetProtocolName() const override { return "Switch Pro Controller"; }
    std::string GetLayoutType() const override { return "nintendo"; }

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

    // Expose initialization state for debug report
    bool IsInitialized() const override { return m_initialized; }
    bool IsIMUEnabled() const { return m_imuEnabled; }
    bool HasCalibration() const { return m_hasCalibration; }

    struct StickCalibration {
        uint16_t centerX = 2048;
        uint16_t centerY = 2048;
        uint16_t minX = 1600; // Default range is roughly 1600 for Switch Pro
        uint16_t minY = 1600;
        uint16_t maxX = 1600;
        uint16_t maxY = 1600;
        bool valid = false;
    };

private:
    struct ImuCalibration {
        std::array<int16_t, 3> factoryAccelOrigin{};
        std::array<int16_t, 3> accelSensitivity{};
        std::array<int16_t, 3> factoryGyroOffset{};
        std::array<int16_t, 3> gyroSensitivity{};
        std::array<int16_t, 3> userAccelOrigin{};
        std::array<int16_t, 3> userGyroOffset{};
        std::array<int16_t, 3> effectiveGyroOffset{};
        std::array<float, 3> accelScale{ 0.000244f, 0.000244f, 0.000244f };
        std::array<float, 3> gyroScale{ 0.070f, 0.070f, 0.070f };
        bool factoryValid = false;
        bool userPresent = false;
        bool factoryLogged = false;
        bool userLogged = false;
    };

    enum class StickSide {
        Left,
        Right
    };

    enum class CalibrationKind {
        Factory,
        User
    };

    enum class UserCalibrationState : uint8_t {
        Unknown,
        Absent,
        Present
    };

    void ParseReport0x3F(const BYTE* report, DWORD size, HidParseResult& result);
    void ParseReport0x30(const BYTE* report, DWORD size, HidParseResult& result);
    void ParseSpiCalibrationReply(const BYTE* report, DWORD size);
    bool ApplyStickCalibration(StickSide side, const BYTE* data, size_t len,
                               CalibrationKind kind);
    void HandleUserCalibrationMagic(StickSide side, const BYTE* data, size_t len);
    void HandleUserCalibrationData(StickSide side, const BYTE* data, size_t len);
    void StorePendingUserCalibration(StickSide side, const BYTE* data, size_t len);
    bool ApplyFactoryImuCalibration(const BYTE* data, size_t len);
    void ApplyUserImuCalibration(const BYTE* data, size_t len);
    bool UpdateImuCalibration();
    void TryFinishInitialization();
    bool SendUsbCommand(HANDLE writeHandle, uint8_t command, const char* commandName);
    bool SendSubcommand(HANDLE writeHandle, uint8_t subcommand, const uint8_t* data,
                        size_t dataLen, const char* commandName);
    bool SendPreparedReport(HANDLE writeHandle, const uint8_t* data, size_t len,
                            const char* commandName);
    bool WaitForInitializationReply(HANDLE readHandle, uint8_t expectedReportId,
                                    uint8_t expectedValue,
                                    uint32_t expectedSpiAddress = 0x10000);
    size_t GetOutputReportLength(size_t fallback) const;

    bool m_initialized = false;
    bool m_imuEnabled = false;
    bool m_fullReportReceived = false;

    // Device variants initialized from devicePath PID
    bool m_isJoyConLeft = false;
    bool m_isJoyConRight = false;
    bool m_isProController = false;

    // Connection type (USB vs Bluetooth)
    bool m_isUSB = false;

    // Packet counter for rumble commands (0x0 - 0xF, loops)
    uint8_t m_packetCounter = 0;
    size_t m_inputReportBytes = 64;
    size_t m_outputReportBytes = 0;

    StickCalibration m_leftCal;
    StickCalibration m_rightCal;
    bool m_hasCalibration = false;
    bool m_calRequested = false;
    bool m_leftFactoryCalibrationApplied = false;
    bool m_rightFactoryCalibrationApplied = false;
    bool m_leftUserCalibrationApplied = false;
    bool m_rightUserCalibrationApplied = false;
    UserCalibrationState m_leftUserCalibrationState = UserCalibrationState::Unknown;
    UserCalibrationState m_rightUserCalibrationState = UserCalibrationState::Unknown;
    std::array<uint8_t, 9> m_pendingLeftUserCalibration{};
    std::array<uint8_t, 9> m_pendingRightUserCalibration{};
    bool m_hasPendingLeftUserCalibration = false;
    bool m_hasPendingRightUserCalibration = false;
    ImuCalibration m_imuCalibration;
    uint64_t m_lastReportTs = 0;
};
