#pragma once
#include <Windows.h>
#include <hidusage.h>
#include <string>
#include <vector>

// ─── 控制器轴映射配置 ────────────────────────

enum class AxisRole {
    LeftStickX,     // 左摇杆水平
    LeftStickY,     // 左摇杆垂直（会被反转）
    RightStickX,    // 右摇杆水平
    RightStickY,    // 右摇杆垂直（会被反转）
    TriggerLeft,    // 左扳机 (范围 0→1)
    TriggerRight,   // 右扳机 (范围 0→1)
    TriggerCombined,// 组合扳机轴（负数为 LT，正数为 RT）
    Ignored,        // 忽略此轴
};

struct AxisMapping {
    USAGE usage;
    AxisRole role;
    bool isInverted = false;
};

enum class HatBase { ZeroBased, OneBased };

struct ControllerProfile {
    std::string name;
    std::vector<AxisMapping> axes;
    HatBase hatBase = HatBase::ZeroBased;
    
    // 按钮映射：HID 按钮索引 → XInput 掩码
    // 索引 0 = HID 按钮 1，依此类推
    std::vector<DWORD> buttonMap;
    
    // 如果为 true，'axes.usage' 被视为轴列表中的索引 (0,1,2...)，
    // 而不是特定的 HID Usage ID。常用于 Nintendo 等非标准设备。
    bool matchByAxisIndex = false;
};
