#pragma once

#include <cstdint>

// 可切换提供者的采集模式。
// 当前主要由 GameInput 使用：
// - Polling:  独立高频线程主动采样。
// - Callback: 使用 GameInput 运行时的 reading callback。
enum class ProviderAcquisitionMode : uint8_t {
    Polling = 0,
    Callback = 1,
};

inline const char* ProviderAcquisitionModeToString(ProviderAcquisitionMode mode) {
    return mode == ProviderAcquisitionMode::Callback ? "callback" : "polling";
}
