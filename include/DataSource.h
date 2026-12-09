#pragma once
#include <string>
#include <cstdint>

// ─── 手柄数据源枚举 ────────────────────────────────────────
// 表示读取手柄数据所使用的底层协议/API。
// Auto = 当前默认 HID + 辅助协议（Protocol Handler / GameInput / XInput 补充）
// XInput = 完全通过 Microsoft XInput API 读取
// GameInput = 完全通过 Microsoft GameInput API 读取
// SteamInput = 完全通过 Steamworks SteamInput API (Action Sets) 读取

enum class DataSource : uint8_t {
    Auto = 0,       // 默认：HID 原始解析 + 辅助协议
    XInput,         // 完全使用 XInput API
    GameInput,      // 完全使用 GameInput API
    SteamInput,     // 完全使用 SteamInput API
};

// 字符串 ↔ 枚举 互转（用于 IPC / 序列化）
inline const char* DataSourceToString(DataSource ds) {
    switch (ds) {
        case DataSource::XInput:     return "xinput";
        case DataSource::GameInput:  return "gameinput";
        case DataSource::SteamInput: return "steaminput";
        default:                     return "auto";
    }
}

inline DataSource StringToDataSource(const std::string& s) {
    if (s == "xinput")    return DataSource::XInput;
    if (s == "gameinput")  return DataSource::GameInput;
    if (s == "steaminput") return DataSource::SteamInput;
    return DataSource::Auto;
}
