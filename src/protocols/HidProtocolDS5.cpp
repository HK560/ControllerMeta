#include "../include/protocols/HidProtocolDS5.h"
#include "GamepadButtons.h"
#include "Logger.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <cwctype>
#include <cstdio>
#include <hidsdi.h>

namespace {
constexpr uint8_t kDsValidFlag0CompatibleVibration = 0x01;
constexpr uint8_t kDsValidFlag2LightbarSetupControlEnable = 0x02;
constexpr uint8_t kDsValidFlag2CompatibleVibration2 = 0x04;

constexpr size_t kDs5UsbOutputReportBytes = 48;
constexpr size_t kDseUsbOutputReportBytes = 64;
}

static inline int16_t ReadInt16LE(const BYTE* p) {
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

// 蓝牙输出报告所需的 CRC32 校验（多项式 0xEDB88320）
#include <mutex>

static uint32_t s_crc32Table[256];

static void EnsureCRC32Table() {
    static std::once_flag initFlag;
    std::call_once(initFlag, []() {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? (0xEDB88320 ^ (c >> 1)) : (c >> 1);
            s_crc32Table[i] = c;
        }
    });
}

uint32_t HidProtocolDS5::CalcCRC32(const uint8_t* data, size_t len) {
    EnsureCRC32Table();
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; ++i)
        crc = (crc >> 8) ^ s_crc32Table[(crc ^ data[i]) & 0xFF];
    return crc ^ 0xFFFFFFFF;
}

void HidProtocolDS5::BuildProfile(ControllerProfile& profile,
                                   const std::string& driverFriendlyName) {
    profile.name = driverFriendlyName.empty() ? "DualSense" : driverFriendlyName;
    profile.hatBase = HatBase::ZeroBased;
    profile.matchByAxisIndex = false;

    // PlayStation HID 轴布局：0x30(LX), 0x31(LY), 0x32(RX), 0x33(LT), 0x34(RT), 0x35(RY)
    profile.axes = {
        { 0x30, AxisRole::LeftStickX,   false },
        { 0x31, AxisRole::LeftStickY,   false },
        { 0x32, AxisRole::RightStickX,  false },
        { 0x33, AxisRole::TriggerLeft,  false },
        { 0x34, AxisRole::TriggerRight, false },
        { 0x35, AxisRole::RightStickY,  false },
    };

    profile.buttonMap.assign(32, 0);
    static const DWORD kSonyBtns[] = {
        CM_BTN_X,                       // 1: Square
        CM_BTN_A,                       // 2: Cross
        CM_BTN_B,                       // 3: Circle
        CM_BTN_Y,                       // 4: Triangle
        CM_BTN_LB,                      // 5: L1
        CM_BTN_RB,                      // 6: R1
        0,                              // 7: L2 digital (analog handled separately)
        0,                              // 8: R2 digital
        CM_BTN_BACK,                    // 9: Share/Create
        CM_BTN_START,                   // 10: Options
        CM_BTN_L3,                      // 11: L3
        CM_BTN_R3,                      // 12: R3
        CM_BTN_GUIDE,                   // 13: PS button → Guide
        CM_BTN_TOUCHPAD,                // 14: Touchpad Click
        CM_BTN_MUTE,                    // 15: Mute button
        CM_BTN_EXTRA_1,                 // 16: Fn Left
        CM_BTN_EXTRA_2,                 // 17: Fn Right
        CM_BTN_PADDLE_1,                // 18: Back Left Paddle
        CM_BTN_PADDLE_2,                // 19: Back Right Paddle
    };
    for (size_t i = 0; i < std::size(kSonyBtns); i++)
        profile.buttonMap[i] = kSonyBtns[i];
}

void HidProtocolDS5::ConfigureHidCaps(const HIDP_CAPS& caps) {
    const size_t outputBytes = static_cast<size_t>(caps.OutputReportByteLength);
    if (outputBytes >= kDs5UsbOutputReportBytes && outputBytes <= std::size(m_outputBuffer)) {
        m_usbOutputReportBytes = outputBytes;
    }
}

void HidProtocolDS5::ResetRuntimeState() {
    m_connType = ConnType::Unknown;
    m_btOutputSeq = 0;
    m_useVibrationV2 = false;
    m_lastLeftMotor = 0.0f;
    m_lastRightMotor = 0.0f;
    m_triggerL = AdaptiveTriggerEffect{};
    m_triggerR = AdaptiveTriggerEffect{};
    m_hasTriggerL = false;
    m_hasTriggerR = false;
    m_writeHandle = INVALID_HANDLE_VALUE;
    m_lastBtRetryTick = 0;
}

void HidProtocolDS5::DetectConnectionType(const std::wstring& devicePath) {
    std::wstring pathLower = devicePath;
    for (auto& c : pathLower) c = towlower(c);

    m_isDualSenseEdge = m_isDualSenseEdge || (pathLower.find(L"pid_0df2") != std::wstring::npos);
    if (pathLower.find(L"bthenum") != std::wstring::npos ||
        pathLower.find(L"{00001124-0000-1000-8000-00805f9b34fb}") != std::wstring::npos) {
        m_connType = ConnType::BluetoothSimple;
    } else if (pathLower.find(L"usb") != std::wstring::npos) {
        m_connType = ConnType::USB;
    }
}

void HidProtocolDS5::BuildCommonOutputPayload(uint8_t (&common)[47], float leftMotor, float rightMotor) const {
    memset(common, 0, sizeof(common));

    // 保留普通 DualSense 的既有报文语义，仅对 DualSense Edge 叠加 v2 兼容震动位
    common[0] = 0xFF;
    common[1] = 0xF7;
    common[2] = static_cast<uint8_t>(std::clamp(rightMotor, 0.0f, 1.0f) * 255.0f);
    common[3] = static_cast<uint8_t>(std::clamp(leftMotor, 0.0f, 1.0f) * 255.0f);

    // 右扳机参数（common[10..20]，11 字节：模式 + 10 参数）
    if (m_hasTriggerR) {
        m_triggerR.Encode(&common[10]);
    } else {
        common[10] = 0x05;
    }

    // 左扳机参数（common[21..31]，11 字节：模式 + 10 参数）
    if (m_hasTriggerL) {
        m_triggerL.Encode(&common[21]);
    } else {
        common[21] = 0x05;
    }

    common[39] = kDsValidFlag2LightbarSetupControlEnable;
    if (m_useVibrationV2) {
        common[39] |= kDsValidFlag2CompatibleVibration2;
    }
    common[41] = 0x02;

    common[43] = m_playerLEDs;
    common[44] = m_lightR;
    common[45] = m_lightG;
    common[46] = m_lightB;
}

size_t HidProtocolDS5::GetUsbOutputReportSize() const {
    if (!m_isDualSenseEdge) {
        return kDs5UsbOutputReportBytes;
    }

    return std::clamp(m_usbOutputReportBytes, kDseUsbOutputReportBytes, std::size(m_outputBuffer));
}

bool HidProtocolDS5::WritePreparedReport(HANDLE writeHandle, size_t reportSize) {
    DWORD written = 0;
    if (WriteFile(writeHandle, m_outputBuffer, static_cast<DWORD>(reportSize), &written, nullptr) &&
        written == reportSize) {
        return true;
    }

    // Fallback: 在某些 Windows 蓝牙协议栈下，对蓝牙 HID 句柄直接执行 WriteFile 可能失败 (如 ERROR_INVALID_FUNCTION)。
    // 此时尝试通过 HidD_SetOutputReport 发送。
    if (HidD_SetOutputReport(writeHandle, m_outputBuffer, static_cast<ULONG>(reportSize))) {
        return true;
    }

    const DWORD err = GetLastError();
    char logBuf[256];
    snprintf(logBuf, sizeof(logBuf),
        "[DualSense] Output report write failed: err=%lu written=%lu expected=%zu mode=%s",
        err,
        static_cast<unsigned long>(written),
        reportSize,
        m_useVibrationV2 ? "compatible_v2" : "legacy");
    LogToFrontend(logBuf, "warn");
    return false;
}

void HidProtocolDS5::OnInitialize(const std::wstring& devicePath,
                                   HANDLE& writeHandle) {
    ResetRuntimeState();
    DetectConnectionType(devicePath);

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
        const DWORD error = GetLastError();
        LogToFrontend("[DualSense][Handshake] Failed to open writable HID handle: error=" +
                      std::to_string(error), "warn");
        return;
    }

    m_writeHandle = writeHandle;

    // 读取 Feature Report 0x05：USB 用于识别设备，蓝牙可借此从精简 0x01 升级到扩展 0x31 报告
    uint8_t featureBuf[64] = {};
    featureBuf[0] = 0x05;
    BOOL ok = HidD_GetFeature(writeHandle, featureBuf, sizeof(featureBuf));
    if (ok) {
        LogToFrontend("[DualSense] Feature report 0x05 read — extended mode enabled.", "info");
    } else {
        LogToFrontend("[DualSense][Handshake] Feature report 0x05 failed: error=" +
                      std::to_string(GetLastError()) + "; input remains in driver-selected mode.", "warn");
    }

    // 普通 DualSense 沿用已验证的 legacy 输出标志，DualSense Edge 优先使用 v2 标志
    m_useVibrationV2 = m_isDualSenseEdge;
    LogToFrontend("[DualSense][Handshake] Initialization completed: variant=" +
                  std::string(m_isDualSenseEdge ? "DualSense Edge" : "DualSense") +
                  ", vibrationFlags=" + (m_useVibrationV2 ? "v2" : "legacy") + ".", "info");

    // 连接初始化时重置自适应扳机为 Off 状态
    AdaptiveTriggerEffect offEffect{};
    offEffect.mode = AdaptiveTriggerMode::Off;
    SetAdaptiveTrigger(false, offEffect, writeHandle);
    SetAdaptiveTrigger(true, offEffect, writeHandle);
}

// 解析 4 字节触控点：[active:1|id:7] [x_lo:8] [x_hi:4|y_lo:4] [y_hi:8]
static void ParseTouchPoint(const BYTE* p, TouchPoint& tp) {
    tp.active = !(p[0] & 0x80);           // bit 7 clear = active
    tp.id = p[0] & 0x7F;                   // bits 0-6
    tp.x = ((p[2] & 0x0F) << 8) | p[1];   // 12-bit X (0-1919)
    tp.y = (p[3] << 4) | ((p[2] & 0xF0) >> 4); // 12-bit Y (0-1079)
}

bool HidProtocolDS5::ParseReport(const BYTE* report, DWORD size,
                                  HidParseResult& result) {
    if (size < 1) return false;

    uint8_t reportId = report[0];

    auto norm8 = [](uint8_t raw) -> float {
        return std::clamp((raw - 128.0f) / 128.0f, -1.0f, 1.0f);
    };

    // 蓝牙精简报告 0x01（10 字节，读取 Feature 0x05 前的默认格式）
    if (reportId == 0x01 && size <= 11) {
        if (size < 10) {
            LogToFrontend("[DS5] Report 0x01 too short: " + std::to_string(size) + " bytes (need 10)", "error");
            return false;
        }

        m_connType = ConnType::BluetoothSimple;

        // 若处于蓝牙 Simple 模式且写句柄有效，每隔 2 秒尝试重新读取 Feature Report 0x05，
        // 促使手柄固件升级到 Extended 0x31 模式（提供完整自适应扳机、触摸板、IMU 与物理扳机锁状态）
        if (m_writeHandle != INVALID_HANDLE_VALUE) {
            const uint64_t now = GetTickCount64();
            if (now - m_lastBtRetryTick >= 2000) {
                m_lastBtRetryTick = now;
                uint8_t featureBuf[64] = {};
                featureBuf[0] = 0x05;
                if (HidD_GetFeature(m_writeHandle, featureBuf, sizeof(featureBuf))) {
                    LogToFrontend("[DualSense] Re-attempted feature report 0x05 — extended mode activated.", "info");
                }
            }
        }

        result.lx =  norm8(report[1]);
        result.ly = -norm8(report[2]);
        result.rx =  norm8(report[3]);
        result.ry = -norm8(report[4]);

        result.rawLX = report[1];
        result.rawLY = report[2];
        result.rawRX = report[3];
        result.rawRY = report[4];

        // Buttons at bytes 5-7
        uint8_t b0 = report[5];
        uint8_t b1 = report[6];
        uint8_t b2 = report[7];

        result.buttons = 0;

        // D-pad: lower 4 bits of b0
        uint8_t hat = b0 & 0x0F;
        switch (hat) {
            case 0: result.buttons |= CM_BTN_UP; break;
            case 1: result.buttons |= CM_BTN_UP | CM_BTN_RIGHT; break;
            case 2: result.buttons |= CM_BTN_RIGHT; break;
            case 3: result.buttons |= CM_BTN_DOWN | CM_BTN_RIGHT; break;
            case 4: result.buttons |= CM_BTN_DOWN; break;
            case 5: result.buttons |= CM_BTN_DOWN | CM_BTN_LEFT; break;
            case 6: result.buttons |= CM_BTN_LEFT; break;
            case 7: result.buttons |= CM_BTN_UP | CM_BTN_LEFT; break;
            default: break; // 8 = neutral
        }

        // Face buttons: upper 4 bits of b0
        if (b0 & 0x10) result.buttons |= CM_BTN_X;  // Square
        if (b0 & 0x20) result.buttons |= CM_BTN_A;  // Cross
        if (b0 & 0x40) result.buttons |= CM_BTN_B;  // Circle
        if (b0 & 0x80) result.buttons |= CM_BTN_Y;  // Triangle

        // Shoulder/system buttons: b1
        if (b1 & 0x01) result.buttons |= CM_BTN_LB;   // L1
        if (b1 & 0x02) result.buttons |= CM_BTN_RB;   // R1
        if (b1 & 0x10) result.buttons |= CM_BTN_BACK;  // Create
        if (b1 & 0x20) result.buttons |= CM_BTN_START; // Options
        if (b1 & 0x40) result.buttons |= CM_BTN_L3;
        if (b1 & 0x80) result.buttons |= CM_BTN_R3;

        // PS button + Touchpad + Mute + DSE buttons: b2
        if (b2 & 0x01) result.buttons |= CM_BTN_GUIDE;    // PS
        if (b2 & 0x02) result.buttons |= CM_BTN_TOUCHPAD; // Touchpad click
        if (b2 & 0x04) result.buttons |= CM_BTN_MUTE;     // Mute
        if (m_isDualSenseEdge) {
            if (b2 & 0x10) result.buttons |= CM_BTN_EXTRA_1;   // Fn Left
            if (b2 & 0x20) result.buttons |= CM_BTN_EXTRA_2;   // Fn Right
            if (b2 & 0x40) result.buttons |= CM_BTN_PADDLE_1;  // Back Left Paddle
            if (b2 & 0x80) result.buttons |= CM_BTN_PADDLE_2;  // Back Right Paddle
        }

        // Triggers at bytes 8-9
        result.triggerL = (float)report[8] / 255.0f;
        result.triggerR = (float)report[9] / 255.0f;
        result.rawLT = report[8];
        result.rawRT = report[9];

        result.valid = true;
        return true;
    }

    // 完整报告数据偏移：USB 0x01 从字节 1 开始，蓝牙 0x31 从字节 2 开始（Windows 下部分路径可能返回截断至 64B 的 0x31）
    int dataOff = 0;

    if (reportId == 0x01 && size >= 64) {
        dataOff = 1;
        m_connType = ConnType::USB;
    } else if (reportId == 0x31 && size >= 12) {
        dataOff = 2;

        if (m_connType != ConnType::BluetoothExtended) {
            m_connType = ConnType::BluetoothExtended;
            LogToFrontend("[DualSense] Bluetooth extended report 0x31 detected.", "info");
        }
    } else {
        if (reportId == 0x01 || reportId == 0x31) {
            const int need = (reportId == 0x01) ? 64 : 12;
            LogToFrontend("[DS5] Report 0x" + std::to_string(reportId) + " too short: " +
                         std::to_string(size) + " bytes (need >= " +
                         std::to_string(need) + ")", "error");
        }
        return false;
    }

    // 报告体布局参考 (github.com/nondebug/dualsense, 相对于 dataOff):
    //   [+0..3]  LX/LY/RX/RY (uint8, center ~0x80)   [+4..5] L2/R2   [+7..9] buttons0..2
    //   [+15..20] gyro XYZ (int16_le)   [+21..26] accel XYZ (int16_le)
    //   [+32..35] touch 0   [+36..39] touch 1   [+41..42] R2/L2 feedback   [+52..53] battery

    if (size < static_cast<DWORD>(dataOff + 10)) {
        LogToFrontend("[DS5] Report too short for button data: " + std::to_string(size) + " bytes", "error");
        return false;
    }

    result.lx =  norm8(report[dataOff + 0]);
    result.ly = -norm8(report[dataOff + 1]);
    result.rx =  norm8(report[dataOff + 2]);
    result.ry = -norm8(report[dataOff + 3]);

    result.rawLX = report[dataOff + 0];
    result.rawLY = report[dataOff + 1];
    result.rawRX = report[dataOff + 2];
    result.rawRY = report[dataOff + 3];

    result.triggerL = report[dataOff + 4] / 255.0f;
    result.triggerR = report[dataOff + 5] / 255.0f;
    result.rawLT = report[dataOff + 4];
    result.rawRT = report[dataOff + 5];

    uint8_t b0 = report[dataOff + 7];
    uint8_t b1 = report[dataOff + 8];
    uint8_t b2 = report[dataOff + 9];

    result.buttons = 0;

    // D-pad: lower 4 bits of b0 (0=N, 1=NE, 2=E, ..., 8=neutral)
    uint8_t hat = b0 & 0x0F;
    switch (hat) {
        case 0: result.buttons |= CM_BTN_UP; break;
        case 1: result.buttons |= CM_BTN_UP | CM_BTN_RIGHT; break;
        case 2: result.buttons |= CM_BTN_RIGHT; break;
        case 3: result.buttons |= CM_BTN_DOWN | CM_BTN_RIGHT; break;
        case 4: result.buttons |= CM_BTN_DOWN; break;
        case 5: result.buttons |= CM_BTN_DOWN | CM_BTN_LEFT; break;
        case 6: result.buttons |= CM_BTN_LEFT; break;
        case 7: result.buttons |= CM_BTN_UP | CM_BTN_LEFT; break;
        default: break; // 8 = neutral
    }

    // Face buttons: upper 4 bits of b0
    if (b0 & 0x10) result.buttons |= CM_BTN_X;  // Square → X
    if (b0 & 0x20) result.buttons |= CM_BTN_A;  // Cross → A
    if (b0 & 0x40) result.buttons |= CM_BTN_B;  // Circle → B
    if (b0 & 0x80) result.buttons |= CM_BTN_Y;  // Triangle → Y

    // Shoulder/trigger digital + system buttons (b1)
    if (b1 & 0x01) result.buttons |= CM_BTN_LB;    // L1
    if (b1 & 0x02) result.buttons |= CM_BTN_RB;    // R1
    // L2/R2 digital (b1 & 0x04/0x08) are redundant with analog triggers
    if (b1 & 0x10) result.buttons |= CM_BTN_BACK;   // Create
    if (b1 & 0x20) result.buttons |= CM_BTN_START;  // Options
    if (b1 & 0x40) result.buttons |= CM_BTN_L3;
    if (b1 & 0x80) result.buttons |= CM_BTN_R3;

    // PS, Touchpad, Mute buttons (b2)
    if (b2 & 0x01) result.buttons |= CM_BTN_GUIDE;    // PS button
    if (b2 & 0x02) result.buttons |= CM_BTN_TOUCHPAD; // Touchpad click
    if (b2 & 0x04) result.buttons |= CM_BTN_MUTE;     // Mute button
    if (m_isDualSenseEdge) {
        if (b2 & 0x10) result.buttons |= CM_BTN_EXTRA_1;   // Fn Left
        if (b2 & 0x20) result.buttons |= CM_BTN_EXTRA_2;   // Fn Right
        if (b2 & 0x40) result.buttons |= CM_BTN_PADDLE_1;  // Back Left Paddle
        if (b2 & 0x80) result.buttons |= CM_BTN_PADDLE_2;  // Back Right Paddle
    }

    // 触摸板
    if (size >= static_cast<DWORD>(dataOff + 40)) {
        ParseTouchPoint(report + dataOff + 32, result.touch[0]);
        ParseTouchPoint(report + dataOff + 36, result.touch[1]);
    }

    // DualSense Edge 物理扳机行程档位
    if (m_isDualSenseEdge && size >= static_cast<DWORD>(dataOff + 50)) {
        const uint8_t triggerLevel = report[dataOff + 49];
        result.triggerStopL = static_cast<int8_t>((triggerLevel >> 4) & 0x03);
        result.triggerStopR = static_cast<int8_t>((triggerLevel >> 6) & 0x03);
    }

    // 电池电量与充电状态
    if (size >= static_cast<DWORD>(dataOff + 53)) {
        uint8_t status0 = report[dataOff + 52];
        uint8_t rawLevel = status0 & 0x0F;
        result.batteryPercent = (rawLevel >= 10) ? 100 : (rawLevel * 10);
        uint8_t chargingStatus = (status0 >> 4) & 0x0F;
        result.batteryCharging = (chargingStatus == 0x01 || chargingStatus == 0x02);
    }

    result.valid = true;
    return true;
}

// IMU 解析（仅完整/扩展报告携带：USB dataOff=1，BT dataOff=2）
void HidProtocolDS5::ParseIMU(const BYTE* report, DWORD size, uint64_t ts,
                               std::deque<IMUSample>& imuBuffer,
                               size_t maxSamples) {
    if (size < 1) return;
    uint8_t reportId = report[0];

    int dataOff = 0;
    if (reportId == 0x01 && size >= 64)
        dataOff = 1;
    else if (reportId == 0x31 && size >= 29)
        dataOff = 2;
    else
        return;

    constexpr DWORD kIMUEnd = 27;
    if (size < static_cast<DWORD>(dataOff + kIMUEnd)) return;

    const BYTE* p = report + dataOff + 15;
    IMUSample s;
    // 陀螺仪 ±2000 deg/s (raw / 16.4)；加速度计 ±4G (raw / 8192)
    s.gyroX  = ReadInt16LE(p + 0) / 16.4f;
    s.gyroY  = ReadInt16LE(p + 2) / 16.4f;
    s.gyroZ  = ReadInt16LE(p + 4) / 16.4f;
    s.accelX = ReadInt16LE(p + 6) / 8192.0f;
    s.accelY = ReadInt16LE(p + 8) / 8192.0f;
    s.accelZ = ReadInt16LE(p + 10) / 8192.0f;
    s.timestamp = ts;

    imuBuffer.push_back(s);
    if (imuBuffer.size() > maxSamples) imuBuffer.pop_front();
}

// 统一输出报告发送（USB 0x02 或 BT 0x31 + CRC32，共享 47 字节 common 布局）
bool HidProtocolDS5::SendOutputReport(HANDLE writeHandle,
                                       float leftMotor, float rightMotor) {
    if (writeHandle == INVALID_HANDLE_VALUE) return false;

    uint8_t common[47] = {};
    BuildCommonOutputPayload(common, leftMotor, rightMotor);

    size_t reportSize = 0;
    if (m_connType == ConnType::BluetoothExtended || m_connType == ConnType::BluetoothSimple) {
        // Bluetooth: report 0x31, 78 bytes total
        memset(m_outputBuffer, 0, 78);
        m_outputBuffer[0] = 0x31;
        m_outputBuffer[1] = (m_btOutputSeq << 4);
        if (++m_btOutputSeq >= 16) m_btOutputSeq = 0;
        
        m_outputBuffer[2] = 0x10; // DS_OUTPUT_TAG
        
        memcpy(m_outputBuffer + 3, common, 47);

        // CRC32 calculation with HID BT seed 0xA2
        uint8_t crcInput[75];
        crcInput[0] = 0xA2;
        memcpy(crcInput + 1, m_outputBuffer, 74);
        uint32_t crc = CalcCRC32(crcInput, 75);

        m_outputBuffer[74] = crc & 0xFF;
        m_outputBuffer[75] = (crc >> 8) & 0xFF;
        m_outputBuffer[76] = (crc >> 16) & 0xFF;
        m_outputBuffer[77] = (crc >> 24) & 0xFF;
        reportSize = 78;
    } else {
        const size_t usbReportSize = GetUsbOutputReportSize();
        memset(m_outputBuffer, 0, usbReportSize);
        m_outputBuffer[0] = 0x02;
        memcpy(m_outputBuffer + 1, common, 47);
        reportSize = usbReportSize;
    }

    if (reportSize == 0) {
        return false;
    }

    return WritePreparedReport(writeHandle, reportSize);
}

bool HidProtocolDS5::SetVibration(float leftMotor, float rightMotor,
                                   HANDLE writeHandle) {
    m_lastLeftMotor = leftMotor;
    m_lastRightMotor = rightMotor;
    return SendOutputReport(writeHandle, leftMotor, rightMotor);
}

bool HidProtocolDS5::SetLightBar(uint8_t r, uint8_t g, uint8_t b,
                                  HANDLE writeHandle) {
    m_lightR = r;
    m_lightG = g;
    m_lightB = b;
    return SendOutputReport(writeHandle, m_lastLeftMotor, m_lastRightMotor);
}

bool HidProtocolDS5::SetPlayerLED(uint8_t mask, HANDLE writeHandle) {
    m_playerLEDs = mask & 0x1F; // 5-bit mask
    return SendOutputReport(writeHandle, m_lastLeftMotor, m_lastRightMotor);
}

bool HidProtocolDS5::SetAdaptiveTrigger(bool isRight, const AdaptiveTriggerEffect& effect,
                                        HANDLE writeHandle) {
    if (isRight) {
        m_triggerR = effect;
        m_hasTriggerR = true;
    } else {
        m_triggerL = effect;
        m_hasTriggerL = true;
    }
    return SendOutputReport(writeHandle, m_lastLeftMotor, m_lastRightMotor);
}
