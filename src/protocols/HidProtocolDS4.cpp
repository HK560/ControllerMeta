#include "../include/protocols/HidProtocolDS4.h"
#include "GamepadButtons.h"
#include "Logger.h"
#include <Xinput.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <hidsdi.h>

static inline int16_t ReadInt16LE(const BYTE* p) {
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint16_t ReadUInt16LE(const BYTE* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

void HidProtocolDS4::BuildProfile(ControllerProfile& profile,
                                   const std::string& driverFriendlyName) {
    profile.name = driverFriendlyName.empty() ? "DualShock 4" : driverFriendlyName;
    profile.hatBase = HatBase::ZeroBased;
    profile.matchByAxisIndex = false;

    // 保留占位 Profile 定义以与配置系统对齐（DS4 实际走私有协议解析）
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
        0,                              // 7: L2 数字量（模拟扳机单独解析）
        0,                              // 8: R2 数字量
        CM_BTN_BACK,                    // 9: Share
        CM_BTN_START,                   // 10: Options
        CM_BTN_L3,                      // 11: L3
        CM_BTN_R3,                      // 12: R3
        CM_BTN_GUIDE,                   // 13: PS -> Guide
        CM_BTN_TOUCHPAD,                // 14: 触摸板按压
    };
    for (size_t i = 0; i < std::size(kSonyBtns); i++)
        profile.buttonMap[i] = kSonyBtns[i];
}

void HidProtocolDS4::OnInitialize(const std::wstring& devicePath,
                                   HANDLE& writeHandle) {
    // 打开可写 HID 句柄，用于震动输出与 Feature Report 查询
    writeHandle = CreateFileW(
        devicePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_OVERLAPPED,
        nullptr
    );

    if (writeHandle == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        LogToFrontend("[DualShock 4][Handshake] Failed to open writable HID handle: error=" +
                      std::to_string(error), "warn");
        return;
    }

    LogToFrontend("[DualShock 4][Handshake] Writable HID channel opened with overlapped I/O.", "info");

    // DS4 蓝牙模式需读取 Feature Report 0x02 或 0x05，触发固件从精简 0x01 升级为完整 0x11 扩展报告
    uint8_t featureBuf[64] = {};
    featureBuf[0] = 0x02;
    if (HidD_GetFeature(writeHandle, featureBuf, sizeof(featureBuf))) {
        LogToFrontend("[DualShock 4][Handshake] Feature report 0x02 read — extended report mode activated.", "info");
    } else {
        featureBuf[0] = 0x05;
        if (HidD_GetFeature(writeHandle, featureBuf, sizeof(featureBuf))) {
            LogToFrontend("[DualShock 4][Handshake] Feature report 0x05 read — extended report mode activated.", "info");
        }
    }
}

// DS4 私有报告格式（通用 HidP_* 无法直接解析）：
//   USB Report 0x01 (64B): [0]=0x01 [1..4]=LX/LY/RX/RY [5..6]=D-pad/Buttons [7]=Counter/PS/TP [8..9]=L2/R2 [13..24]=IMU [30]=Battery [33]=num_touch [34..42]=touch[0]
//   BT Report 0x11..0x19 (78-79B): [0]=ID [1..2]=header [3..78]=同 USB（偏移+3）[75..78]=CRC-32
// 参考：Linux hid-sony/hid-playstation, SDL2 SDL_hidapi_ps4.c, psdevwiki.com
bool HidProtocolDS4::ParseReport(const BYTE* report, DWORD size,
                                  HidParseResult& result) {
    if (!report || size < 10) return false;

    uint8_t reportId = report[0];
    size_t offset = 0;

    if (reportId == 0x01) {
        if (size < 64) {
            LogToFrontend("[DS4] USB report 0x01 too short: " + std::to_string(size) + " bytes (need 64)", "error");
            return false;
        }
        m_connType = ConnType::USB;
        offset = 1;
    }
    else if (reportId >= 0x11 && reportId <= 0x19) {
        if (size < 78) {
            LogToFrontend("[DS4] Bluetooth report 0x" + std::to_string(reportId) + " too short: " + std::to_string(size) + " bytes (need 78)", "error");
            return false;
        }
        m_connType = ConnType::Bluetooth;
        offset = 3;

        static bool logged = false;
        if (!logged) {
            char buf[256];
            snprintf(buf, sizeof(buf),
                "[DS4 BT] size=%u, first 16 bytes: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                size, report[0], report[1], report[2], report[3], report[4], report[5], report[6], report[7],
                report[8], report[9], report[10], report[11], report[12], report[13], report[14], report[15]);
            LogToFrontend(buf, "info");
            logged = true;
        }
    }
    else {
        return false;
    }

    const BYTE* data = report + offset;

    // 摇杆 (data[0..3])：0=左/上，128=中心，255=右/下
    auto normalize = [](uint8_t raw) -> float {
        float v = (raw - 128.0f) / 128.0f;
        return std::clamp(v, -1.0f, 1.0f);
    };

    result.lx = normalize(data[0]);
    result.ly = -normalize(data[1]);
    result.rx = normalize(data[2]);
    result.ry = -normalize(data[3]);

    result.rawLX = data[0];
    result.rawLY = data[1];
    result.rawRX = data[2];
    result.rawRY = data[3];

    // 扳机 (data[7..8])
    result.triggerL = (float)data[7] / 255.0f;
    result.triggerR = (float)data[8] / 255.0f;
    result.rawLT = data[7];
    result.rawRT = data[8];

    // 按钮解析
    result.buttons = 0;

    uint8_t byte4 = data[4];
    uint8_t dpad = byte4 & 0x0F;
    uint8_t face = byte4 >> 4;

    if (dpad != 8) {
        if (dpad == 0 || dpad == 1 || dpad == 7) result.buttons |= CM_BTN_UP;
        if (dpad == 1 || dpad == 2 || dpad == 3) result.buttons |= CM_BTN_RIGHT;
        if (dpad == 3 || dpad == 4 || dpad == 5) result.buttons |= CM_BTN_DOWN;
        if (dpad == 5 || dpad == 6 || dpad == 7) result.buttons |= CM_BTN_LEFT;
    }

    if (face & 0x01) result.buttons |= CM_BTN_X;  // Square
    if (face & 0x02) result.buttons |= CM_BTN_A;  // Cross
    if (face & 0x04) result.buttons |= CM_BTN_B;  // Circle
    if (face & 0x08) result.buttons |= CM_BTN_Y;  // Triangle

    uint8_t byte5 = data[5];
    if (byte5 & 0x01) result.buttons |= CM_BTN_LB;
    if (byte5 & 0x02) result.buttons |= CM_BTN_RB;
    // bit2/bit3 为数字 L2/R2，此处仅使用模拟扳机值
    if (byte5 & 0x10) result.buttons |= CM_BTN_BACK;
    if (byte5 & 0x20) result.buttons |= CM_BTN_START;
    if (byte5 & 0x40) result.buttons |= CM_BTN_L3;
    if (byte5 & 0x80) result.buttons |= CM_BTN_R3;

    uint8_t byte6 = data[6];
    if (byte6 & 0x01) result.buttons |= CM_BTN_GUIDE;
    if (byte6 & 0x02) result.buttons |= CM_BTN_TOUCHPAD;

    // 电池电量 (data[29])
    if (m_connType == ConnType::USB && size >= offset + 31) {
        uint8_t batteryByte = data[29];
        uint8_t level = batteryByte & 0x0F;
        bool cable = (batteryByte & 0x10) != 0;

        if (level <= 10) {
            result.batteryPercent = level * 10;
        } else if (level == 11) {
            result.batteryPercent = 100;
        }
        result.batteryCharging = cable;
    }
    else if (m_connType == ConnType::Bluetooth && size >= offset + 33) {
        uint8_t btBattery = data[29];
        uint8_t level = btBattery & 0x0F;
        result.batteryPercent = (level * 10 > 100) ? 100 : (level * 10);
        result.batteryCharging = (btBattery & 0x10) != 0;
    }

    // 触摸板解析：data[32] 为包数 (USB <= 3, BT <= 4)，后续每包 9 字节。
    // 必须校验 num_touch_reports > 0 并读取最后一包 (numReports - 1)，
    // 否则无触控时 0x00 字节会被误判为坐标 (0, 0) 激活，且蓝牙多包会丢释放态。
    result.touch[0].active = false;
    result.touch[0].id = 0;
    result.touch[0].x = 0;
    result.touch[0].y = 0;
    result.touch[1].active = false;
    result.touch[1].id = 0;
    result.touch[1].x = 0;
    result.touch[1].y = 0;

    if (size >= offset + 33) {
        uint8_t numReports = data[32];
        const uint8_t maxAllowedReports = (m_connType == ConnType::Bluetooth) ? 4 : 3;
        if (numReports > maxAllowedReports) {
            numReports = maxAllowedReports;
        }

        if (numReports > 0) {
            size_t latestIdx = numReports - 1;
            size_t touchOffset = 33 + latestIdx * 9;

            if (size >= offset + touchOffset + 9) {
                const BYTE* tp = data + touchOffset;

                auto parseFinger = [](const BYTE* p, TouchPoint& outPt) {
                    uint8_t contact = p[0];
                    bool active = (contact & 0x80) == 0; // bit 7: 0=active, 1=inactive
                    outPt.active = active;
                    outPt.id = contact & 0x7F;
                    if (active) {
                        uint32_t raw = p[1] | (static_cast<uint32_t>(p[2]) << 8) | (static_cast<uint32_t>(p[3]) << 16);
                        outPt.x = static_cast<uint16_t>(raw & 0xFFF);
                        outPt.y = static_cast<uint16_t>((raw >> 12) & 0xFFF);
                    } else {
                        outPt.x = 0;
                        outPt.y = 0;
                    }
                };

                parseFinger(tp + 1, result.touch[0]);
                parseFinger(tp + 5, result.touch[1]);
            }
        }
    }

    result.valid = true;
    return true;
}

// IMU 解析：按 psdevwiki 顺序为 gyro X,Y,Z + accel X,Y,Z（USB 偏移 13，蓝牙偏移 15）
// 陀螺仪量程 ±2000 °/s (16.4 LSB/(°/s))，加速度计 ±8g (8192 LSB/g)
void HidProtocolDS4::ParseIMU(const BYTE* report, DWORD size, uint64_t ts,
                               std::deque<IMUSample>& imuBuffer,
                               size_t maxSamples) {
    if (!report || size < 10) return;

    size_t offset = 0;
    uint8_t reportId = report[0];

    if (reportId == 0x01) {
        if (size < 25) return;
        offset = 13;
    }
    else if (reportId >= 0x11 && reportId <= 0x19) {
        if (size < 28) return;
        offset = 15;
    }
    else {
        return;
    }

    const BYTE* p = report + offset;
    IMUSample s;

    float gyroX  = ReadInt16LE(p + 0) / 16.4f;
    float gyroY  = ReadInt16LE(p + 2) / 16.4f;
    float gyroZ  = ReadInt16LE(p + 4) / 16.4f;
    float accelX = ReadInt16LE(p + 6) / 8192.0f;
    float accelY = ReadInt16LE(p + 8) / 8192.0f;
    float accelZ = ReadInt16LE(p + 10) / 8192.0f;

    s.gyroX  = gyroX;
    s.gyroY  = gyroY;
    s.gyroZ  = gyroZ;
    s.accelX = accelX;
    s.accelY = accelY;
    s.accelZ = accelZ;
    s.timestamp = ts;

    imuBuffer.push_back(s);
    if (imuBuffer.size() > maxSamples) imuBuffer.pop_front();
}

// 震动输出：USB 使用 0x05 (32B)，蓝牙使用 0x11 (79B 含 CRC-32)
bool HidProtocolDS4::SetVibration(float leftMotor, float rightMotor,
                                   HANDLE writeHandle) {
    if (writeHandle == INVALID_HANDLE_VALUE) return false;

    if (m_writePending) {
        DWORD bytes;
        if (GetOverlappedResult(writeHandle, &m_ov, &bytes, FALSE)) {
            m_writePending = false;
        }
        else if (GetLastError() != ERROR_IO_PENDING) {
            m_writePending = false;
        }
        else {
            // 停止指令尽量短暂等待完成，其余中间震动指令在通道忙时直接跳过
            if (leftMotor == 0.0f && rightMotor == 0.0f) {
                WaitForSingleObject(writeHandle, 10);
                if (GetOverlappedResult(writeHandle, &m_ov, &bytes, FALSE)) {
                    m_writePending = false;
                } else {
                    return true;
                }
            } else {
                return true;
            }
        }
    }

    uint8_t left  = static_cast<uint8_t>(std::clamp(leftMotor,  0.0f, 1.0f) * 255.0f);
    uint8_t right = static_cast<uint8_t>(std::clamp(rightMotor, 0.0f, 1.0f) * 255.0f);
    size_t reportSize = 0;

    if (m_connType == ConnType::USB) {
        memset(m_outputBuffer, 0, 32);
        m_outputBuffer[0] = 0x05;
        m_outputBuffer[1] = 0xFF;  // Rumble enable mask
        m_outputBuffer[4] = right;
        m_outputBuffer[5] = left;
        m_outputBuffer[6] = 0x00; m_outputBuffer[7] = 0x00; m_outputBuffer[8] = 0x40; // 默认蓝灯
        reportSize = 32;
    }
    else if (m_connType == ConnType::Bluetooth) {
        memset(m_outputBuffer, 0, 79);
        m_outputBuffer[0] = 0x11;
        m_outputBuffer[1] = 0xC0;
        m_outputBuffer[2] = 0x20;
        m_outputBuffer[3] = 0xFF;  // Rumble enable mask
        m_outputBuffer[6] = right;
        m_outputBuffer[7] = left;
        m_outputBuffer[8] = 0x00; m_outputBuffer[9] = 0x00; m_outputBuffer[10] = 0x40;

        uint32_t crc = CalcCRC32(m_outputBuffer, 75);
        m_outputBuffer[75] = crc & 0xFF;
        m_outputBuffer[76] = (crc >> 8) & 0xFF;
        m_outputBuffer[77] = (crc >> 16) & 0xFF;
        m_outputBuffer[78] = (crc >> 24) & 0xFF;
        reportSize = 79;
    }

    if (reportSize > 0) {
        m_ov.Offset = 0;
        m_ov.OffsetHigh = 0;
        if (!WriteFile(writeHandle, m_outputBuffer, (DWORD)reportSize, nullptr, &m_ov)) {
            if (GetLastError() == ERROR_IO_PENDING) {
                m_writePending = true;
            } else {
                // Fallback: 在某些 Windows 蓝牙协议栈下，对蓝牙 HID 句柄执行 WriteFile 可能失败，尝试 HidD_SetOutputReport
                if (HidD_SetOutputReport(writeHandle, m_outputBuffer, (ULONG)reportSize)) {
                    m_writePending = false;
                }
            }
        } else {
            m_writePending = false;
        }
    }

    return true;
}

// CRC-32 校验（多项式 0xEDB88320，用于蓝牙输出报告）
uint32_t HidProtocolDS4::CalcCRC32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            uint32_t mask = (crc & 1) ? 0xFFFFFFFF : 0;
            crc = (crc >> 1) ^ (0xEDB88320 & mask);
        }
    }
    return ~crc;
}
