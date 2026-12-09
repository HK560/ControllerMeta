#pragma once
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cmath>

// 自适应扳机模式与参数（DualSense / DualSense Edge）
enum class AdaptiveTriggerMode : uint8_t {
    Off = 0,
    Feedback = 1,  // 连续阻力
    Weapon = 2,    // 扳机扣动分段阻断（半自动手感）
    Vibration = 3, // 频域脉冲震动
    Slope = 4,     // 线性斜率阻力
    Machine = 5    // 连发高频脉冲效果
};

struct AdaptiveTriggerEffect {
    AdaptiveTriggerMode mode = AdaptiveTriggerMode::Off;
    uint8_t startPos = 0;       // 0-9 (Weapon: 2-7)
    uint8_t endPos = 0;         // (Weapon: 3-8, Slope: 1-9)
    uint8_t strength = 0;       // 0-8
    uint8_t endStrength = 0;    // Slope/Machine: 1-8
    uint8_t frequency = 0;      // 震动频率 Hz (0-255)

    // 编码为 11 字节 DualSense HID 负载（模式字节 + 10 个参数字节）
    void Encode(uint8_t out[11]) const {
        std::memset(out, 0, 11);
        switch (mode) {
        case AdaptiveTriggerMode::Off:
        default:
            out[0] = 0x05; // Official Off mode
            break;
        case AdaptiveTriggerMode::Feedback: {
            uint8_t pos = std::clamp<uint8_t>(startPos, 0, 9);
            uint8_t str = std::clamp<uint8_t>(strength, 0, 8);
            if (str == 0) {
                out[0] = 0x05;
                break;
            }
            uint8_t forceValue = (str - 1) & 0x07;
            uint32_t forceZones = 0;
            uint16_t activeZones = 0;
            for (int i = pos; i < 10; ++i) {
                forceZones |= (static_cast<uint32_t>(forceValue) << (3 * i));
                activeZones |= (static_cast<uint16_t>(1) << i);
            }
            out[0] = 0x21; // Feedback mode
            out[1] = static_cast<uint8_t>(activeZones & 0xFF);
            out[2] = static_cast<uint8_t>((activeZones >> 8) & 0xFF);
            out[3] = static_cast<uint8_t>(forceZones & 0xFF);
            out[4] = static_cast<uint8_t>((forceZones >> 8) & 0xFF);
            out[5] = static_cast<uint8_t>((forceZones >> 16) & 0xFF);
            out[6] = static_cast<uint8_t>((forceZones >> 24) & 0xFF);
            break;
        }
        case AdaptiveTriggerMode::Weapon: {
            uint8_t sPos = std::clamp<uint8_t>(startPos, 2, 7);
            uint8_t ePos = std::clamp<uint8_t>(endPos, static_cast<uint8_t>(sPos + 1), 8);
            uint8_t str = std::clamp<uint8_t>(strength, 0, 8);
            if (str == 0) {
                out[0] = 0x05;
                break;
            }
            uint16_t zones = static_cast<uint16_t>((1 << sPos) | (1 << ePos));
            out[0] = 0x25; // Weapon mode
            out[1] = static_cast<uint8_t>(zones & 0xFF);
            out[2] = static_cast<uint8_t>((zones >> 8) & 0xFF);
            out[3] = static_cast<uint8_t>(str - 1);
            break;
        }
        case AdaptiveTriggerMode::Vibration: {
            uint8_t pos = std::clamp<uint8_t>(startPos, 0, 9);
            uint8_t amp = std::clamp<uint8_t>(strength, 0, 8);
            uint8_t freq = frequency;
            if (amp == 0 || freq == 0) {
                out[0] = 0x05;
                break;
            }
            uint8_t strValue = (amp - 1) & 0x07;
            uint32_t ampZones = 0;
            uint16_t activeZones = 0;
            for (int i = pos; i < 10; ++i) {
                ampZones |= (static_cast<uint32_t>(strValue) << (3 * i));
                activeZones |= (static_cast<uint16_t>(1) << i);
            }
            out[0] = 0x26; // Vibration mode
            out[1] = static_cast<uint8_t>(activeZones & 0xFF);
            out[2] = static_cast<uint8_t>((activeZones >> 8) & 0xFF);
            out[3] = static_cast<uint8_t>(ampZones & 0xFF);
            out[4] = static_cast<uint8_t>((ampZones >> 8) & 0xFF);
            out[5] = static_cast<uint8_t>((ampZones >> 16) & 0xFF);
            out[6] = static_cast<uint8_t>((ampZones >> 24) & 0xFF);
            out[9] = freq;
            break;
        }
        case AdaptiveTriggerMode::Slope: {
            uint8_t sPos = std::clamp<uint8_t>(startPos, 0, 8);
            uint8_t ePos = std::clamp<uint8_t>(endPos, static_cast<uint8_t>(sPos + 1), 9);
            uint8_t sStr = std::clamp<uint8_t>(strength, 1, 8);
            uint8_t eStr = std::clamp<uint8_t>(endStrength, 1, 8);

            float slope = static_cast<float>(eStr - sStr) / (ePos - sPos);
            uint32_t forceZones = 0;
            uint16_t activeZones = 0;
            for (int i = sPos; i < 10; ++i) {
                uint8_t st = (i <= ePos) ? static_cast<uint8_t>(std::round(sStr + slope * (i - sPos))) : eStr;
                st = std::clamp<uint8_t>(st, 1, 8);
                uint8_t forceValue = (st - 1) & 0x07;
                forceZones |= (static_cast<uint32_t>(forceValue) << (3 * i));
                activeZones |= (static_cast<uint16_t>(1) << i);
            }
            out[0] = 0x21; // Feedback mode with slope
            out[1] = static_cast<uint8_t>(activeZones & 0xFF);
            out[2] = static_cast<uint8_t>((activeZones >> 8) & 0xFF);
            out[3] = static_cast<uint8_t>(forceZones & 0xFF);
            out[4] = static_cast<uint8_t>((forceZones >> 8) & 0xFF);
            out[5] = static_cast<uint8_t>((forceZones >> 16) & 0xFF);
            out[6] = static_cast<uint8_t>((forceZones >> 24) & 0xFF);
            break;
        }
        case AdaptiveTriggerMode::Machine: {
            uint8_t sPos = std::clamp<uint8_t>(startPos, 0, 8);
            uint8_t ePos = std::clamp<uint8_t>(endPos, static_cast<uint8_t>(sPos + 1), 9);
            uint8_t strA = std::clamp<uint8_t>(strength, 1, 8);
            uint8_t strB = std::clamp<uint8_t>(endStrength, 1, 8);
            uint8_t freq = (frequency == 0) ? 10 : frequency;
            uint16_t zones = static_cast<uint16_t>((1 << sPos) | (1 << ePos));
            uint8_t strengthPair = static_cast<uint8_t>(((strA - 1) & 0x07) | (((strB - 1) & 0x07) << 3));

            out[0] = 0x27; // Machine mode
            out[1] = static_cast<uint8_t>(zones & 0xFF);
            out[2] = static_cast<uint8_t>((zones >> 8) & 0xFF);
            out[3] = strengthPair;
            out[4] = freq;
            out[5] = 0x02; // period
            break;
        }
        }
    }
};
