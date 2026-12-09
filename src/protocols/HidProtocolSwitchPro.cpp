#include "../include/protocols/HidProtocolSwitchPro.h"
#include "GamepadButtons.h"
#include "Logger.h"
#include <Xinput.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <windows.h>
#include <hidsdi.h>

#pragma comment(lib, "hid.lib")

//https://github.com/dekuNukem/Nintendo_Switch_Reverse_Engineering

namespace {
constexpr uint16_t kFactoryStickCalibrationAddress = 0x603D;
constexpr uint16_t kFactoryRightStickCalibrationAddress = 0x6046;
constexpr uint16_t kUserLeftMagicAddress = 0x8010;
constexpr uint16_t kUserLeftCalibrationAddress = 0x8012;
constexpr uint16_t kUserRightMagicAddress = 0x801B;
constexpr uint16_t kUserRightCalibrationAddress = 0x801D;
constexpr uint16_t kFactoryImuCalibrationAddress = 0x6020;
constexpr uint16_t kUserImuCalibrationAddress = 0x8026;
constexpr uint8_t kUserCalibrationMagic0 = 0xB2;
constexpr uint8_t kUserCalibrationMagic1 = 0xA1;
constexpr uint8_t kStickCalibrationBytes = 9;
constexpr uint8_t kFactoryImuCalibrationBytes = 24;
constexpr uint8_t kUserImuCalibrationBytes = 20;
constexpr DWORD kInitializationReplyTimeoutMs = 500;

int16_t ReadInt16LE(const BYTE* p) {
    return static_cast<int16_t>(static_cast<uint16_t>(p[0]) |
                                (static_cast<uint16_t>(p[1]) << 8));
}
} // namespace

// ═══════════════════════════════════════════════════════════════
// Profile
// ═══════════════════════════════════════════════════════════════
void HidProtocolSwitchPro::BuildProfile(ControllerProfile& profile,
                                         const std::string& driverFriendlyName) {
    // Switch Pro uses direct byte parsing, not HidP_* API.
    // Profile is not used for axis mapping, but we populate it
    // for consistency with the debug report.
    profile.name = driverFriendlyName.empty() ? "Switch Pro Controller" : driverFriendlyName;
    profile.hatBase = HatBase::ZeroBased;
    profile.axes.clear();
    profile.buttonMap.clear();
    profile.matchByAxisIndex = false;
}

// ═══════════════════════════════════════════════════════════════
// Initialization
// ═══════════════════════════════════════════════════════════════
void HidProtocolSwitchPro::ConfigureHidCaps(const HIDP_CAPS& caps) {
    const size_t inputBytes = static_cast<size_t>(caps.InputReportByteLength);
    if (inputBytes >= 2 && inputBytes <= 65) {
        m_inputReportBytes = inputBytes;
    }
    const size_t outputBytes = static_cast<size_t>(caps.OutputReportByteLength);
    if (outputBytes >= 2 && outputBytes <= 65) {
        m_outputReportBytes = outputBytes;
    }
}

void HidProtocolSwitchPro::OnInitialize(const std::wstring& devicePath,
                                         HANDLE& writeHandle) {
    // Detect USB vs Bluetooth by checking device path
    // USB path: \\?\HID#VID_057E&PID_2009#...
    // Bluetooth path: \\?\HID#{00001124-0000-1000-8000-00805f9b34fb}_VID&0002057e_PID&2009#...
    std::wstring lowerPath = devicePath;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::towlower);
    bool hasBluetoothGuid = (lowerPath.find(L"{00001124-0000-1000-8000-00805f9b34fb}") != std::wstring::npos);

    m_isUSB = !hasBluetoothGuid;

    char msg[128];
    snprintf(msg, sizeof(msg), "[Switch] Connection type: %s (detected from path)",
             m_isUSB ? "USB" : "Bluetooth");
    LogToFrontend(msg, "info");

    // Open writable HID handle for output reports (rumble, subcommands)
    writeHandle = CreateFileW(
        devicePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr
    );

    if (writeHandle == INVALID_HANDLE_VALUE) {
        LogToFrontend("[Switch][Handshake] Failed to open writable HID handle: error=" +
                      std::to_string(GetLastError()), "warn");
        return;
    }

    LogToFrontend("[Switch][Handshake] Writable HID channel opened: outputReportBytes=" +
                  std::to_string(m_outputReportBytes) + ".", "debug");

    HANDLE initializationReadHandle = INVALID_HANDLE_VALUE;
    if (m_isUSB) {
        initializationReadHandle = CreateFileW(
            devicePath.c_str(),
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,
            nullptr
        );
        if (initializationReadHandle == INVALID_HANDLE_VALUE) {
            LogToFrontend("[Switch][Handshake] Failed to open initialization input channel: error=" +
                          std::to_string(GetLastError()) + ". Falling back to Raw Input replies.", "warn");
        } else {
            LogToFrontend("[Switch][Handshake] Initialization input channel opened.", "debug");
        }
    }

    // Determine specific device variant by parsing devicePath (VID 057E)
    // devicePath format example: \\?\hid#vid_057e&pid_2006&...
    // Bluetooth format may be different: \\?\HID#{00001124-0000-1000-8000-00805f9b34fb}_VID&0002057e_PID&2009#...
    // Reuse lowerPath from above
    m_isJoyConLeft = (lowerPath.find(L"pid_2006") != std::wstring::npos || lowerPath.find(L"pid&2006") != std::wstring::npos);
    m_isJoyConRight = (lowerPath.find(L"pid_2007") != std::wstring::npos || lowerPath.find(L"pid&2007") != std::wstring::npos);
    m_isProController = (lowerPath.find(L"pid_2009") != std::wstring::npos || lowerPath.find(L"pid&2009") != std::wstring::npos);

    // If no specific variant detected, assume Pro Controller (most common case)
    if (!m_isJoyConLeft && !m_isJoyConRight && !m_isProController) {
        m_isProController = true;
        LogToFrontend("[Switch] Could not detect specific variant from path, assuming Pro Controller.", "info");
    }

    std::string variantName = "Switch Controller";
    if (m_isJoyConLeft) variantName = "Joy-Con (L)";
    else if (m_isJoyConRight) variantName = "Joy-Con (R)";
    else if (m_isProController) variantName = "Switch Pro";

    LogToFrontend("[Switch] Variant detected: " + variantName, "info");

    bool initSuccess = true;
    const bool waitForReplies = initializationReadHandle != INVALID_HANDLE_VALUE;

    auto sendUsbAndWait = [&](uint8_t command, const char* name, int attempts = 2) {
        for (int attempt = 1; attempt <= attempts; ++attempt) {
            if (SendUsbCommand(writeHandle, command, name) &&
                (!waitForReplies || WaitForInitializationReply(
                    initializationReadHandle, 0x81, command))) {
                return true;
            }
        }
        return false;
    };

    auto sendSubcommandAndWait = [&](uint8_t subcommand, const uint8_t* data,
                                     size_t dataLen, const char* name,
                                     uint32_t spiAddress = 0x10000,
                                     int attempts = 2) {
        for (int attempt = 1; attempt <= attempts; ++attempt) {
            if (SendSubcommand(writeHandle, subcommand, data, dataLen, name) &&
                (!waitForReplies || WaitForInitializationReply(
                    initializationReadHandle, 0x21, subcommand, spiAddress))) {
                return true;
            }
        }
        return false;
    };

    // 仅 USB 需要 0x80 系列握手指令，否则 Windows 会将手柄维持在无 IMU 的精简 0x3F 模式
    if (m_isUSB) {
        LogToFrontend("[Switch] USB connection detected, running handshake.", "info");
        if (!sendUsbAndWait(0x01, "USB connection status")) {
            initSuccess = false;
        } else {
            if (!sendUsbAndWait(0x02, "USB handshake")) {
                initSuccess = false;
            } else {
                if (!sendUsbAndWait(0x03, "USB baudrate 3M")) {
                    LogToFrontend("[Switch] USB baudrate command failed; continuing with default baudrate.", "warn");
                }

                if (!sendUsbAndWait(0x02, "USB handshake confirm")) {
                    initSuccess = false;
                }

                if (initSuccess) {
                    // 任天堂固件可能不对 0x04 返回 ACK，因此追加发送可应答的 0x33 探针确认 UART 子命令通道存活
                    SendUsbCommand(writeHandle, 0x04, "USB no-timeout");
                    if (!sendSubcommandAndWait(0x33, nullptr, 0,
                                               "USB no-timeout confirmation")) {
                        initSuccess = false;
                    }
                }
            }
            Sleep(10);

            if (!SendUsbCommand(writeHandle, 0x02, "USB handshake confirm")) {
                initSuccess = false;
            }
            Sleep(10);

            // 该指令可能无应答，但输出传输本身可防止手柄在 USB 模式下超时断开
            SendUsbCommand(writeHandle, 0x04, "USB no-timeout");
            Sleep(10);
        }
    } else {
        LogToFrontend("[Switch] Bluetooth connection detected; skipping USB handshake.", "info");
    }

    // 子命令 0x03：将输入报告切换为 0x30 完整标准模式（USB 与蓝牙均需此步才会有 IMU 数据）
    const uint8_t setModeData[1] = { 0x30 };
    if (initSuccess && !sendSubcommandAndWait(
            0x03, setModeData, sizeof(setModeData), "Set mode 0x30")) {
        LogToFrontend("[Switch] Failed to set report mode 0x30. IMU may not work.", "warn");
        initSuccess = false;
    } else if (initSuccess) {
        LogToFrontend("[Switch] Set input report mode to 0x30.", "info");
    }
    if (!waitForReplies) Sleep(50);

    // 子命令 0x40：启用 6 轴 IMU 传感器
    const uint8_t enableImuData[1] = { 0x01 };
    if (initSuccess && sendSubcommandAndWait(
            0x40, enableImuData, sizeof(enableImuData), "Enable IMU")) {
        m_imuEnabled = true;
        LogToFrontend("[Switch] IMU enabled successfully.", "info");
    } else if (initSuccess) {
        LogToFrontend("[Switch] Failed to enable IMU. Gyroscope data will not be available.", "warn");
    }
    if (!waitForReplies) Sleep(20);

    // 从 SPI Flash 读取摇杆与 IMU 校准参数（优先使用有效 B2 A1 用户校准覆盖出厂值）
    if (initSuccess) {
        auto requestSpiRead = [&](uint16_t address, uint8_t length, const char* name,
                                  int attempts = 1) {
            const uint8_t readSpiData[5] = {
                static_cast<uint8_t>(address & 0xFF),
                static_cast<uint8_t>((address >> 8) & 0xFF),
                0x00,
                0x00,
                length
            };
            const bool sent = sendSubcommandAndWait(
                0x10, readSpiData, sizeof(readSpiData), name, address, attempts);
            if (sent) {
                m_calRequested = true;
                if (!waitForReplies) Sleep(15);
            }
            return sent;
        };

        if (!requestSpiRead(kFactoryStickCalibrationAddress, 18,
                            "Read factory stick calibration", 2)) {
            initSuccess = false;
        }
        requestSpiRead(kUserLeftMagicAddress, 2, "Read left user calibration magic");
        requestSpiRead(kUserLeftCalibrationAddress, kStickCalibrationBytes, "Read left user stick calibration");
        requestSpiRead(kUserRightMagicAddress, 2, "Read right user calibration magic");
        requestSpiRead(kUserRightCalibrationAddress, kStickCalibrationBytes, "Read right user stick calibration");
        requestSpiRead(kFactoryImuCalibrationAddress, kFactoryImuCalibrationBytes,
                       "Read factory IMU calibration");
        requestSpiRead(kUserImuCalibrationAddress, kUserImuCalibrationBytes,
                       "Read user IMU calibration");
        LogToFrontend("[Switch] Stick and IMU calibration data requested.", "info");
    }

    if (waitForReplies && !m_fullReportReceived) {
        WaitForInitializationReply(initializationReadHandle, 0x30, 0x00);
    }

    if (initializationReadHandle != INVALID_HANDLE_VALUE) {
        CloseHandle(initializationReadHandle);
    }

    if (initSuccess) {
        LogToFrontend("[Switch] Initialization commands sent; awaiting report 0x30 and stick calibration replies.", "info");
    } else {
        LogToFrontend("[Switch] Initialization commands incomplete; fallback input reports remain available.", "warn");
    }
}

size_t HidProtocolSwitchPro::GetOutputReportLength(size_t fallback) const {
    return m_outputReportBytes >= 2 ? m_outputReportBytes : fallback;
}

bool HidProtocolSwitchPro::SendPreparedReport(HANDLE writeHandle, const uint8_t* data,
                                              size_t len, const char* commandName) {
    if (writeHandle == INVALID_HANDLE_VALUE || !data || len == 0) return false;

    DWORD written = 0;
    bool success = false;
    if (m_isUSB) {
        success = HidD_SetOutputReport(writeHandle, const_cast<uint8_t*>(data), static_cast<ULONG>(len)) != FALSE;
        if (!success) {
            success = WriteFile(writeHandle, data, static_cast<DWORD>(len), &written, nullptr) &&
                      written == static_cast<DWORD>(len);
        }
    } else {
        success = WriteFile(writeHandle, data, static_cast<DWORD>(len), &written, nullptr) &&
                  written == static_cast<DWORD>(len);
    }

    if (!success) {
        char msg[160];
        snprintf(msg, sizeof(msg), "[Switch] %s failed (error=%lu).", commandName, GetLastError());
        LogToFrontend(msg, "warn");
    }
    return success;
}

bool HidProtocolSwitchPro::WaitForInitializationReply(HANDLE readHandle,
                                                       uint8_t expectedReportId,
                                                       uint8_t expectedValue,
                                                       uint32_t expectedSpiAddress) {
    if (readHandle == INVALID_HANDLE_VALUE) return false;

    HANDLE eventHandle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!eventHandle) {
        LogToFrontend("[Switch][Handshake] Failed to create initialization read event.", "warn");
        return false;
    }

    const ULONGLONG deadline = GetTickCount64() + kInitializationReplyTimeoutMs;
    std::array<BYTE, 65> report{};
    bool matched = false;

    while (GetTickCount64() < deadline) {
        OVERLAPPED overlapped{};
        overlapped.hEvent = eventHandle;
        ResetEvent(eventHandle);

        const DWORD bytesToRead = static_cast<DWORD>(
            std::min(m_inputReportBytes, report.size()));
        const BOOL started = ReadFile(readHandle, report.data(), bytesToRead,
                                      nullptr, &overlapped);
        if (!started && GetLastError() != ERROR_IO_PENDING) {
            LogToFrontend("[Switch][Handshake] Initialization ReadFile failed: error=" +
                          std::to_string(GetLastError()), "warn");
            break;
        }

        const ULONGLONG now = GetTickCount64();
        const DWORD remaining = now < deadline
            ? static_cast<DWORD>(deadline - now)
            : 0;
        const DWORD waitResult = started
            ? WAIT_OBJECT_0
            : WaitForSingleObject(eventHandle, remaining);
        if (waitResult != WAIT_OBJECT_0) {
            CancelIoEx(readHandle, &overlapped);
            DWORD ignored = 0;
            GetOverlappedResult(readHandle, &overlapped, &ignored, TRUE);
            break;
        }

        DWORD bytesRead = 0;
        if (!GetOverlappedResult(readHandle, &overlapped, &bytesRead, FALSE) ||
            bytesRead == 0) {
            continue;
        }

        HidParseResult ignoredState;
        ParseReport(report.data(), bytesRead, ignoredState);

        if (expectedReportId == 0x81) {
            matched = bytesRead >= 2 && report[0] == 0x81 &&
                      report[1] == expectedValue;
        } else if (expectedReportId == 0x21) {
            matched = bytesRead >= 20 && report[0] == 0x21 &&
                      (report[13] & 0x80) != 0 && report[14] == expectedValue;
            if (matched && expectedSpiAddress <= 0xFFFF) {
                const uint16_t address = static_cast<uint16_t>(
                    report[15] | (static_cast<uint16_t>(report[16]) << 8));
                matched = address == expectedSpiAddress;
            }
        } else if (expectedReportId == 0x30) {
            matched = report[0] == 0x30;
        }

        if (matched) break;
    }

    CloseHandle(eventHandle);

    char msg[176];
    if (matched) {
        snprintf(msg, sizeof(msg),
                 "[Switch][Handshake] Received report 0x%02X reply for 0x%02X.",
                 expectedReportId, expectedValue);
        LogToFrontend(msg, "debug");
    } else {
        snprintf(msg, sizeof(msg),
                 "[Switch][Handshake] Timed out waiting for report 0x%02X reply to 0x%02X.",
                 expectedReportId, expectedValue);
        LogToFrontend(msg, "warn");
    }
    return matched;
}

bool HidProtocolSwitchPro::SendUsbCommand(HANDLE writeHandle, uint8_t command,
                                          const char* commandName) {
    std::array<uint8_t, 65> report{};
    const size_t len = std::min(GetOutputReportLength(64), report.size());
    report[0] = 0x80;
    report[1] = command;
    return SendPreparedReport(writeHandle, report.data(), len, commandName);
}

bool HidProtocolSwitchPro::SendSubcommand(HANDLE writeHandle, uint8_t subcommand,
                                          const uint8_t* data, size_t dataLen,
                                          const char* commandName) {
    std::array<uint8_t, 65> report{};
    const size_t fallbackLen = m_isUSB ? 64 : 49;
    const size_t len = std::min(GetOutputReportLength(fallbackLen), report.size());
    if (dataLen > len || 11 + dataLen > len) return false;

    report[0] = 0x01;
    report[1] = m_packetCounter;
    m_packetCounter = (m_packetCounter + 1) & 0x0F;

    constexpr uint8_t neutralRumble[8] = { 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40 };
    std::memcpy(report.data() + 2, neutralRumble, sizeof(neutralRumble));
    report[10] = subcommand;
    if (data && dataLen > 0) {
        std::memcpy(report.data() + 11, data, dataLen);
    }

    return SendPreparedReport(writeHandle, report.data(), len, commandName);
}

bool HidProtocolSwitchPro::ParseReport(const BYTE* report, DWORD size,
                                        HidParseResult& result) {
    if (size < 1) return false;

    uint8_t reportId = report[0];
    if (reportId == 0x3F) {
        ParseReport0x3F(report, size, result);
        return true;
    } else if (reportId == 0x30 || reportId == 0x31 || reportId == 0x32 || reportId == 0x33) {
        ParseReport0x30(report, size, result);
        if (reportId == 0x30) {
            m_fullReportReceived = true;
            TryFinishInitialization();
        }
        return true;
    } else if (reportId == 0x21) {
        ParseSpiCalibrationReply(report, size);
        // 0x21 在标准输入包后附带子命令应答，按钮与摇杆偏移与 0x30 一致
        ParseReport0x30(report, size, result);
        return true;
    } else if (reportId == 0x81) {
        // USB 握手 ACK 不含控制器输入状态，静默消费避免误报未知报告
        return true;
    }

    static uint32_t lastUnknownLog = 0;
    if (GetTickCount() - lastUnknownLog > 5000) {
        char msg[64];
        snprintf(msg, sizeof(msg), "[Switch] Unknown report ID: 0x%02X, size: %d", reportId, (int)size);
        LogToFrontend(msg, "debug");
        lastUnknownLog = GetTickCount();
    }

    return false; // Unknown report ID, let GamepadHID try generic path
}

void HidProtocolSwitchPro::ParseSpiCalibrationReply(const BYTE* report, DWORD size) {
    if (size < 20) return;

    const uint8_t ack = report[13];
    const uint8_t replyToSubcommand = report[14];
    if ((ack & 0x80) == 0 || replyToSubcommand != 0x10) {
        return;
    }

    const uint16_t address = static_cast<uint16_t>(report[15] | (report[16] << 8));
    const uint8_t requestedLength = report[19];
    const BYTE* spi = report + 20;
    const size_t availableBytes = size > 20 ? static_cast<size_t>(size - 20) : 0;

    auto hasReplyBytes = [&](size_t need) {
        if (requestedLength < need || availableBytes < need) {
            char msg[128];
            snprintf(msg, sizeof(msg), "[Switch] SPI reply 0x%04X too short: len=%u size=%lu",
                     address, requestedLength, size);
            LogToFrontend(msg, "warn");
            return false;
        }
        return true;
    };

    switch (address) {
    case kFactoryStickCalibrationAddress:
        if (hasReplyBytes(kStickCalibrationBytes)) {
            ApplyStickCalibration(StickSide::Left, spi, requestedLength, CalibrationKind::Factory);
        }
        if (hasReplyBytes(kStickCalibrationBytes * 2)) {
            ApplyStickCalibration(StickSide::Right, spi + kStickCalibrationBytes,
                                  requestedLength - kStickCalibrationBytes, CalibrationKind::Factory);
        }
        break;
    case kFactoryRightStickCalibrationAddress:
        if (hasReplyBytes(kStickCalibrationBytes)) {
            ApplyStickCalibration(StickSide::Right, spi, requestedLength, CalibrationKind::Factory);
        }
        break;
    case kUserLeftMagicAddress:
        if (hasReplyBytes(2)) {
            HandleUserCalibrationMagic(StickSide::Left, spi, requestedLength);
        }
        break;
    case kUserRightMagicAddress:
        if (hasReplyBytes(2)) {
            HandleUserCalibrationMagic(StickSide::Right, spi, requestedLength);
        }
        break;
    case kUserLeftCalibrationAddress:
        if (hasReplyBytes(kStickCalibrationBytes)) {
            HandleUserCalibrationData(StickSide::Left, spi, requestedLength);
        }
        break;
    case kUserRightCalibrationAddress:
        if (hasReplyBytes(kStickCalibrationBytes)) {
            HandleUserCalibrationData(StickSide::Right, spi, requestedLength);
        }
        break;
    case kFactoryImuCalibrationAddress:
        if (hasReplyBytes(kFactoryImuCalibrationBytes)) {
            ApplyFactoryImuCalibration(spi, requestedLength);
        }
        break;
    case kUserImuCalibrationAddress:
        if (hasReplyBytes(kUserImuCalibrationBytes)) {
            ApplyUserImuCalibration(spi, requestedLength);
        }
        break;
    default:
        break;
    }
}

bool HidProtocolSwitchPro::ApplyFactoryImuCalibration(const BYTE* data, size_t len) {
    if (!data || len < kFactoryImuCalibrationBytes) return false;
    if (m_imuCalibration.factoryValid) return true;

    for (size_t axis = 0; axis < 3; ++axis) {
        m_imuCalibration.factoryAccelOrigin[axis] = ReadInt16LE(data + axis * 2);
        m_imuCalibration.accelSensitivity[axis] = ReadInt16LE(data + 6 + axis * 2);
        m_imuCalibration.factoryGyroOffset[axis] = ReadInt16LE(data + 12 + axis * 2);
        m_imuCalibration.gyroSensitivity[axis] = ReadInt16LE(data + 18 + axis * 2);
    }
    m_imuCalibration.factoryValid = true;

    bool updated = UpdateImuCalibration();
    if (!updated && m_imuCalibration.userPresent) {
        m_imuCalibration.userPresent = false;
        LogToFrontend("[Switch] Ignoring invalid user IMU calibration.", "warn");
        updated = UpdateImuCalibration();
    }
    if (!updated) {
        m_imuCalibration.factoryValid = false;
        LogToFrontend("[Switch] Ignoring invalid factory IMU calibration; using nominal scales.", "warn");
        return false;
    }
    return true;
}

void HidProtocolSwitchPro::ApplyUserImuCalibration(const BYTE* data, size_t len) {
    if (!data || len < kUserImuCalibrationBytes ||
        data[0] != kUserCalibrationMagic0 || data[1] != kUserCalibrationMagic1) {
        return;
    }

    for (size_t axis = 0; axis < 3; ++axis) {
        m_imuCalibration.userAccelOrigin[axis] = ReadInt16LE(data + 2 + axis * 2);
        m_imuCalibration.userGyroOffset[axis] = ReadInt16LE(data + 14 + axis * 2);
    }
    m_imuCalibration.userPresent = true;

    if (m_imuCalibration.factoryValid && !UpdateImuCalibration()) {
        m_imuCalibration.userPresent = false;
        UpdateImuCalibration();
        LogToFrontend("[Switch] Ignoring invalid user IMU calibration.", "warn");
    }
}

bool HidProtocolSwitchPro::UpdateImuCalibration() {
    if (!m_imuCalibration.factoryValid) return false;

    std::array<float, 3> accelScale{};
    std::array<float, 3> gyroScale{};
    std::array<int16_t, 3> gyroOffset{};
    for (size_t axis = 0; axis < 3; ++axis) {
        const int16_t accelOrigin = m_imuCalibration.userPresent
            ? m_imuCalibration.userAccelOrigin[axis]
            : m_imuCalibration.factoryAccelOrigin[axis];
        gyroOffset[axis] = m_imuCalibration.userPresent
            ? m_imuCalibration.userGyroOffset[axis]
            : m_imuCalibration.factoryGyroOffset[axis];
        const int accelDenominator = static_cast<int>(m_imuCalibration.accelSensitivity[axis]) -
                                     static_cast<int>(accelOrigin);
        const int gyroDenominator = static_cast<int>(m_imuCalibration.gyroSensitivity[axis]) -
                                    static_cast<int>(gyroOffset[axis]);
        if (accelDenominator <= 0 || gyroDenominator <= 0) return false;
        accelScale[axis] = 4.0f / static_cast<float>(accelDenominator);
        gyroScale[axis] = 936.0f / static_cast<float>(gyroDenominator);
    }

    m_imuCalibration.accelScale = accelScale;
    m_imuCalibration.gyroScale = gyroScale;
    m_imuCalibration.effectiveGyroOffset = gyroOffset;

    bool& logged = m_imuCalibration.userPresent
        ? m_imuCalibration.userLogged
        : m_imuCalibration.factoryLogged;
    if (!logged) {
        char msg[320];
        snprintf(msg, sizeof(msg),
                 "[Switch] Applied %s IMU calibration: accelScale=[%.7f,%.7f,%.7f], gyroOffset=[%d,%d,%d], gyroScale=[%.7f,%.7f,%.7f].",
                 m_imuCalibration.userPresent ? "user+factory" : "factory",
                 accelScale[0], accelScale[1], accelScale[2],
                 gyroOffset[0], gyroOffset[1], gyroOffset[2],
                 gyroScale[0], gyroScale[1], gyroScale[2]);
        LogToFrontend(msg, "info");
        logged = true;
    }
    return true;
}

bool HidProtocolSwitchPro::ApplyStickCalibration(StickSide side, const BYTE* data,
                                                 size_t len, CalibrationKind kind) {
    if (!data || len < kStickCalibrationBytes) return false;
    if (kind == CalibrationKind::Factory) {
        if (side == StickSide::Left && m_leftUserCalibrationApplied) return true;
        if (side == StickSide::Right && m_rightUserCalibrationApplied) return true;
        if (side == StickSide::Left && m_leftFactoryCalibrationApplied) return true;
        if (side == StickSide::Right && m_rightFactoryCalibrationApplied) return true;
    } else {
        if (side == StickSide::Left && m_leftUserCalibrationApplied) return true;
        if (side == StickSide::Right && m_rightUserCalibrationApplied) return true;
    }

    auto unpack12 = [](const BYTE* b, uint16_t* out) {
        out[0] = static_cast<uint16_t>(((static_cast<uint16_t>(b[1]) << 8) & 0x0F00) | b[0]);
        out[1] = static_cast<uint16_t>((static_cast<uint16_t>(b[2]) << 4) | (b[1] >> 4));
    };

    uint16_t values[6]{};
    unpack12(data, &values[0]);
    unpack12(data + 3, &values[2]);
    unpack12(data + 6, &values[4]);

    uint16_t centerX = 0;
    uint16_t centerY = 0;
    uint16_t minBelowX = 0;
    uint16_t minBelowY = 0;
    uint16_t maxAboveX = 0;
    uint16_t maxAboveY = 0;

    if (side == StickSide::Left) {
        // Left order: max-above-center, center, min-below-center.
        maxAboveX = values[0];
        maxAboveY = values[1];
        centerX = values[2];
        centerY = values[3];
        minBelowX = values[4];
        minBelowY = values[5];
    } else {
        // Right order: center, min-below-center, max-above-center.
        centerX = values[0];
        centerY = values[1];
        minBelowX = values[2];
        minBelowY = values[3];
        maxAboveX = values[4];
        maxAboveY = values[5];
    }

    auto plausibleAxis = [](uint16_t center, uint16_t minBelow, uint16_t maxAbove) {
        if (center > 4095 || minBelow == 0 || maxAbove == 0) return false;
        const int minValue = static_cast<int>(center) - static_cast<int>(minBelow);
        const int maxValue = static_cast<int>(center) + static_cast<int>(maxAbove);
        return minValue >= 0 && maxValue <= 4095 && minValue < center && center < maxValue;
    };

    if (!plausibleAxis(centerX, minBelowX, maxAboveX) ||
        !plausibleAxis(centerY, minBelowY, maxAboveY)) {
        LogToFrontend("[Switch] Ignoring invalid stick calibration data.", "warn");
        return false;
    }

    StickCalibration& cal = side == StickSide::Left ? m_leftCal : m_rightCal;
    cal.centerX = centerX;
    cal.centerY = centerY;
    cal.minX = minBelowX;
    cal.minY = minBelowY;
    cal.maxX = maxAboveX;
    cal.maxY = maxAboveY;
    cal.valid = true;

    if (kind == CalibrationKind::User) {
        if (side == StickSide::Left) {
            m_leftUserCalibrationApplied = true;
        } else {
            m_rightUserCalibrationApplied = true;
        }
    } else {
        if (side == StickSide::Left) {
            m_leftFactoryCalibrationApplied = true;
        } else {
            m_rightFactoryCalibrationApplied = true;
        }
    }

    m_hasCalibration = m_leftCal.valid || m_rightCal.valid;
    TryFinishInitialization();
    const char* sideName = side == StickSide::Left ? "left" : "right";
    const char* sourceName = kind == CalibrationKind::User ? "user" : "factory";
    char msg[128];
    snprintf(msg, sizeof(msg), "[Switch] Applied %s %s stick calibration.", sourceName, sideName);
    LogToFrontend(msg, "info");
    return true;
}

void HidProtocolSwitchPro::TryFinishInitialization() {
    if (m_initialized || !m_fullReportReceived) return;

    const bool calibrationReady =
        (m_isProController && m_leftCal.valid && m_rightCal.valid) ||
        (m_isJoyConLeft && m_leftCal.valid) ||
        (m_isJoyConRight && m_rightCal.valid);
    if (!calibrationReady) return;

    m_initialized = true;
    LogToFrontend("[Switch] Fully initialized: report 0x30 confirmed and stick calibration applied.", "info");
}

void HidProtocolSwitchPro::HandleUserCalibrationMagic(StickSide side, const BYTE* data,
                                                      size_t len) {
    if (!data || len < 2) return;

    const bool present = data[0] == kUserCalibrationMagic0 && data[1] == kUserCalibrationMagic1;
    UserCalibrationState& state = side == StickSide::Left
        ? m_leftUserCalibrationState
        : m_rightUserCalibrationState;
    state = present ? UserCalibrationState::Present : UserCalibrationState::Absent;

    if (!present) {
        if (side == StickSide::Left) {
            m_hasPendingLeftUserCalibration = false;
        } else {
            m_hasPendingRightUserCalibration = false;
        }
        return;
    }

    const bool hasPending = side == StickSide::Left
        ? m_hasPendingLeftUserCalibration
        : m_hasPendingRightUserCalibration;
    if (!hasPending) return;

    const auto& pending = side == StickSide::Left
        ? m_pendingLeftUserCalibration
        : m_pendingRightUserCalibration;
    ApplyStickCalibration(side, pending.data(), pending.size(), CalibrationKind::User);

    if (side == StickSide::Left) {
        m_hasPendingLeftUserCalibration = false;
    } else {
        m_hasPendingRightUserCalibration = false;
    }
}

void HidProtocolSwitchPro::HandleUserCalibrationData(StickSide side, const BYTE* data,
                                                     size_t len) {
    if (!data || len < kStickCalibrationBytes) return;

    const UserCalibrationState state = side == StickSide::Left
        ? m_leftUserCalibrationState
        : m_rightUserCalibrationState;
    if (state == UserCalibrationState::Present) {
        ApplyStickCalibration(side, data, len, CalibrationKind::User);
    } else if (state == UserCalibrationState::Unknown) {
        StorePendingUserCalibration(side, data, len);
    }
}

void HidProtocolSwitchPro::StorePendingUserCalibration(StickSide side, const BYTE* data,
                                                       size_t len) {
    if (!data || len < kStickCalibrationBytes) return;
    auto& pending = side == StickSide::Left
        ? m_pendingLeftUserCalibration
        : m_pendingRightUserCalibration;
    std::memcpy(pending.data(), data, pending.size());
    if (side == StickSide::Left) {
        m_hasPendingLeftUserCalibration = true;
    } else {
        m_hasPendingRightUserCalibration = true;
    }
}

// 精简报告 0x3F（USB 初始化前或蓝牙精简模式）
void HidProtocolSwitchPro::ParseReport0x3F(const BYTE* report, DWORD size,
                                            HidParseResult& result) {
    if (size < 12) {
        LogToFrontend("[Switch] Report 0x3F too short: " + std::to_string(size) + " bytes (need 12)", "error");
        return;
    }

    // Sticks: 16-bit little-endian, center ~32767
    auto norm16 = [](uint16_t raw) -> float {
        return std::clamp((raw - 32767.0f) / 32767.0f, -1.0f, 1.0f);
    };

    uint16_t lx = (uint16_t)(report[4] | (report[5] << 8));
    uint16_t ly = (uint16_t)(report[6] | (report[7] << 8));
    uint16_t rx = (uint16_t)(report[8] | (report[9] << 8));
    uint16_t ry = (uint16_t)(report[10] | (report[11] << 8));

    result.lx = norm16(lx);
    result.ly = -norm16(ly);
    result.rx = norm16(rx);
    result.ry = -norm16(ry);

    result.rawLX = lx;
    result.rawLY = ly;
    result.rawRX = rx;
    result.rawRY = ry;

    // Buttons byte 1: Y=b0, X=b1, B=b2, A=b3, R=b6, ZR=b7
    // Buttons byte 2: Minus=b0, Plus=b1, RS=b2, LS=b3, Home=b4, Capture=b5
    uint8_t b1 = report[1];
    uint8_t b2 = report[2];

    result.buttons = 0;
    // Nintendo ABXY -> Xbox ABXY physical layout
    if (b1 & 0x04) result.buttons |= CM_BTN_A;           // Nintendo B -> Xbox A
    if (b1 & 0x08) result.buttons |= CM_BTN_B;           // Nintendo A -> Xbox B
    if (b1 & 0x01) result.buttons |= CM_BTN_X;           // Nintendo Y -> Xbox X
    if (b1 & 0x02) result.buttons |= CM_BTN_Y;           // Nintendo X -> Xbox Y

    // Shoulders
    if (b1 & 0x40) result.buttons |= CM_BTN_LB;          // L
    if (b1 & 0x80) result.buttons |= CM_BTN_RB;          // R

    // Shared buttons
    if (b2 & 0x04) result.buttons |= CM_BTN_BACK;        // Minus
    if (b2 & 0x08) result.buttons |= CM_BTN_START;       // Plus
    if (b2 & 0x10) result.buttons |= CM_BTN_L3;          // LS
    if (b2 & 0x20) result.buttons |= CM_BTN_R3;          // RS
    if (b2 & 0x40) result.buttons |= CM_BTN_GUIDE;       // Home/Guide

    // ZL/ZR as triggers (digital in 0x3F mode)
    result.triggerL = (b2 & 0x01) ? 1.0f : 0.0f;
    result.triggerR = (b2 & 0x02) ? 1.0f : 0.0f;
    result.rawLT = (b2 & 0x01) ? 255 : 0;
    result.rawRT = (b2 & 0x02) ? 255 : 0;
    
    // D-pad hat: 0=N,1=NE,2=E,3=SE,4=S,5=SW,6=W,7=NW,8=neutral
    uint8_t hat = report[3];
    switch (hat) {
        case 0: result.buttons |= CM_BTN_UP; break;
        case 1: result.buttons |= CM_BTN_UP | CM_BTN_RIGHT; break;
        case 2: result.buttons |= CM_BTN_RIGHT; break;
        case 3: result.buttons |= CM_BTN_DOWN | CM_BTN_RIGHT; break;
        case 4: result.buttons |= CM_BTN_DOWN; break;
        case 5: result.buttons |= CM_BTN_DOWN | CM_BTN_LEFT; break;
        case 6: result.buttons |= CM_BTN_LEFT; break;
        case 7: result.buttons |= CM_BTN_UP | CM_BTN_LEFT; break;
        default: break;
    }

    result.valid = true;
}

// 完整标准报告 0x30（USB 初始化后）
void HidProtocolSwitchPro::ParseReport0x30(const BYTE* report, DWORD size,
                                            HidParseResult& result) {
    if (size < 12) {
        LogToFrontend("[Switch] Report 0x30 too short: " + std::to_string(size) + " bytes (need 12)", "error");
        return;
    }

    // Unpack 12-bit stick values
    // Left stick is at bytes 6-8. Right stick is at bytes 9-11.
    uint16_t rawLX = (uint16_t)(report[6] | ((report[7] & 0x0F) << 8));
    uint16_t rawLY = (uint16_t)((report[7] >> 4) | (report[8] << 4));
    uint16_t rawRX = (uint16_t)(report[9] | ((report[10] & 0x0F) << 8));
    uint16_t rawRY = (uint16_t)((report[10] >> 4) | (report[11] << 4));

    // Helper for calibrated normalization
    auto normCalibrated = [](uint16_t raw, uint16_t center, uint16_t minOffset, uint16_t maxOffset) -> float {
        if (minOffset == 0 || maxOffset == 0) {
            return std::clamp((raw - 2048.0f) / 2048.0f, -1.0f, 1.0f);
        }

        float val = 0.0f;
        if (raw >= center) {
            // Distance from center / range to max
            val = (float)(raw - center) / (float)maxOffset;
        } else {
            // Distance from center / range to min
            val = (float)(raw - center) / (float)minOffset;
        }
        return std::clamp(val, -1.0f, 1.0f);
    };

    if (m_isProController || m_isJoyConLeft) {
        result.lx = normCalibrated(rawLX, m_leftCal.centerX, m_leftCal.minX, m_leftCal.maxX);
        result.ly = normCalibrated(rawLY, m_leftCal.centerY, m_leftCal.minY, m_leftCal.maxY);
        result.rawLX = rawLX;
        result.rawLY = rawLY;
    } else {
        result.lx = 0.0f;
        result.ly = 0.0f;
        result.rawLX = 2048;
        result.rawLY = 2048;
    }

    if (m_isProController || m_isJoyConRight) {
        result.rx = normCalibrated(rawRX, m_rightCal.centerX, m_rightCal.minX, m_rightCal.maxX);
        result.ry = normCalibrated(rawRY, m_rightCal.centerY, m_rightCal.minY, m_rightCal.maxY);
        result.rawRX = rawRX;
        result.rawRY = rawRY;
    } else {
        result.rx = 0.0f;
        result.ry = 0.0f;
        result.rawRX = 2048;
        result.rawRY = 2048;
    }

    // Button bytes:
    // Byte 3 (right side): Y=b0, X=b1, B=b2, A=b3, SR=b4, SL=b5, R=b6, ZR=b7
    // Byte 4 (shared):     Minus=b0, Plus=b1, RS=b2, LS=b3, Home=b4, Capture=b5
    // Byte 5 (left side):  Down=b0, Up=b1, Right=b2, Left=b3, SR=b4, SL=b5, L=b6, ZL=b7
    uint8_t bR = report[3];
    uint8_t bS = report[4];
    uint8_t bL = report[5];

    result.buttons = 0;
    // Nintendo ABXY → CM_BTN ABXY layout
    if (bR & 0x04) result.buttons |= CM_BTN_A;              // Nintendo B → A
    if (bR & 0x08) result.buttons |= CM_BTN_B;              // Nintendo A → B
    if (bR & 0x01) result.buttons |= CM_BTN_X;              // Nintendo Y → X
    if (bR & 0x02) result.buttons |= CM_BTN_Y;              // Nintendo X → Y
    if (bR & 0x40) result.buttons |= CM_BTN_RB;             // R
    if (bL & 0x40) result.buttons |= CM_BTN_LB;             // L
    if (bS & 0x01) result.buttons |= CM_BTN_BACK;           // Minus
    if (bS & 0x02) result.buttons |= CM_BTN_START;          // Plus
    if (bS & 0x04) result.buttons |= CM_BTN_R3;             // RS
    if (bS & 0x08) result.buttons |= CM_BTN_L3;             // LS
    if (bS & 0x10) result.buttons |= CM_BTN_GUIDE;          // Home/Guide

    // D-pad (byte 5 lower 4 bits)
    if (bL & 0x01) result.buttons |= CM_BTN_DOWN;
    if (bL & 0x02) result.buttons |= CM_BTN_UP;
    if (bL & 0x04) result.buttons |= CM_BTN_RIGHT;
    if (bL & 0x08) result.buttons |= CM_BTN_LEFT;

    // ZL/ZR as triggers (digital in 0x30 mode)
    result.triggerL = (bL & 0x80) ? 1.0f : 0.0f;
    result.triggerR = (bR & 0x80) ? 1.0f : 0.0f;
    result.rawLT = (bL & 0x80) ? 255 : 0;
    result.rawRT = (bR & 0x80) ? 255 : 0;

    result.valid = true;
}

// IMU 解析：Report 0x30 从字节 13 起包含 3 组样本（每组 12B：accel XYZ + gyro XYZ）
// 参考：dekuNukem/Nintendo_Switch_Reverse_Engineering
void HidProtocolSwitchPro::ParseIMU(const BYTE* report, DWORD size, uint64_t ts,
                                     std::deque<IMUSample>& imuBuffer,
                                     size_t maxSamples) {
    if (!m_imuEnabled) return;
    if (size < 1) return;
    const uint8_t reportId = report[0];
    if (reportId != 0x30 && reportId != 0x31 && reportId != 0x32 && reportId != 0x33) return;
    if (size < 13 + 36) return; // 3 samples × 12 bytes = 36 bytes

    uint64_t dt = (m_lastReportTs > 0 && ts > m_lastReportTs) ? (ts - m_lastReportTs) : 0;
    m_lastReportTs = ts;

    bool useAdaptiveDt = (dt >= 100 && dt <= 30000);
    double stepUs = useAdaptiveDt ? (static_cast<double>(dt) / 3.0) : 5000.0;

    for (int i = 0; i < 3; i++) {
        const BYTE* p = report + 13 + i * 12;

        IMUSample s;
        // Switch Pro IMU layout: accel XYZ, gyro XYZ (all little-endian int16)
        float ax = ReadInt16LE(p + 0) * m_imuCalibration.accelScale[0];
        float ay = ReadInt16LE(p + 2) * m_imuCalibration.accelScale[1];
        float az = ReadInt16LE(p + 4) * m_imuCalibration.accelScale[2];
        float gx = (ReadInt16LE(p + 6) - m_imuCalibration.effectiveGyroOffset[0]) *
                   m_imuCalibration.gyroScale[0];
        float gy = (ReadInt16LE(p + 8) - m_imuCalibration.effectiveGyroOffset[1]) *
                   m_imuCalibration.gyroScale[1];
        float gz = (ReadInt16LE(p + 10) - m_imuCalibration.effectiveGyroOffset[2]) *
                   m_imuCalibration.gyroScale[2];

        // Apply Joy-Con physical layout inversions
        if (m_isJoyConLeft) {
            s.accelX = -ax;
            s.accelY = -ay;
            s.accelZ = az;
            s.gyroX  = -gx;
            s.gyroY  = gy;
            s.gyroZ  = gz;
        } else if (m_isJoyConRight) {
            s.accelX = ax;
            s.accelY = ay;
            s.accelZ = az;
            s.gyroX  = gx;
            s.gyroY  = -gy;
            s.gyroZ  = gz;
        } else {
            // Switch Pro Controller
            // Based on testing: correct axis mapping
            s.accelX = ay;   // X = original Y
            s.accelY = -ax;  // Y = -original X
            s.accelZ = az;   // Z = original Z
            s.gyroX  = -gy;  // Pitch (up/down) - inverted
            s.gyroY  = gz;   // Yaw (turn left/right) - correct
            s.gyroZ  = -gx;  // Roll (tilt left/right) - correct
        }

        if (useAdaptiveDt) {
            uint64_t offsetUs = static_cast<uint64_t>((i + 1) * stepUs);
            s.timestamp = (ts > dt ? ts - dt : 0) + offsetUs;
        } else {
            s.timestamp = ts - (2 - i) * 5000; // microseconds
        }

        imuBuffer.push_back(s);
        if (imuBuffer.size() > maxSamples) imuBuffer.pop_front();
    }
}

// HD Rumble 震动输出（按 dekuNukem 文档：LF=160Hz, HF=320Hz 编码为 4 字节震动块）
bool HidProtocolSwitchPro::SetVibration(float leftMotor, float rightMotor,
                                         HANDLE writeHandle) {
    if (writeHandle == INVALID_HANDLE_VALUE) return false;

    auto encodeRumble = [](float amp, uint8_t out[4]) {
        if (amp <= 0.0f) {
            out[0] = 0x00; out[1] = 0x01; out[2] = 0x40; out[3] = 0x40;
            return;
        }

        amp = std::clamp(amp, 0.0f, 1.0f);
        
        // HF (320Hz): (0xA0 - 0x60) * 4 = 0x0100; LF (160Hz): 0x80 - 0x40 = 0x40
        uint16_t hf = 0x0100;
        uint8_t lf  = 0x40;
        
        uint8_t encoded_hex_amp = 0;
        if (amp > 0.23f)
            encoded_hex_amp = (uint8_t)std::round(std::log2f(amp * 8.7f) * 32.f);
        else if (amp > 0.12f)
            encoded_hex_amp = (uint8_t)std::round(std::log2f(amp * 17.f) * 16.f);
        else
            encoded_hex_amp = (uint8_t)std::round(std::log2f(amp * 1.5f + 1.25f) * 128.f);

        uint8_t hf_amp = (encoded_hex_amp * 2) & 0xFF;
        
        // LF 振幅低 7 位写入 Byte 3，奇偶位写入 Byte 2 最高位
        uint8_t lf_amp_byte = (encoded_hex_amp / 2) + 64;
        uint8_t lf_amp_msb = (encoded_hex_amp % 2) != 0 ? 0x80 : 0x00;

        out[0] = hf & 0xFF;
        out[1] = hf_amp + ((hf >> 8) & 0xFF);
        out[2] = lf + lf_amp_msb;
        out[3] = lf_amp_byte;
    };

    uint8_t buf[65] = {};
    buf[0] = 0x10; // Rumble-only output report ID
    buf[1] = m_packetCounter; // Timer (GlobalPacketNumber, increments 0x0-0xF)
    m_packetCounter = (m_packetCounter + 1) & 0x0F; // Increment and wrap to 0x0-0xF

    uint8_t rumbleL[4], rumbleR[4];
    encodeRumble(leftMotor,  rumbleL);
    encodeRumble(rightMotor, rumbleR);

    buf[2] = rumbleL[0]; buf[3] = rumbleL[1]; buf[4] = rumbleL[2]; buf[5] = rumbleL[3];
    buf[6] = rumbleR[0]; buf[7] = rumbleR[1]; buf[8] = rumbleR[2]; buf[9] = rumbleR[3];

    const size_t sendLen = std::min(GetOutputReportLength(m_isUSB ? 64 : 49), sizeof(buf));
    return SendPreparedReport(writeHandle, buf, sendLen, "Set rumble");
}
