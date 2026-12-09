#pragma once
#include <cstdint>
#include <string>

// 独立工具窗口可向后端按需订阅的数据流位掩码
enum ToolSubscriptionFlags : uint32_t {
    kToolSubNone          = 0,
    kToolSubDeviceList    = 1u << 0, // 设备列表与当前选中设备变更
    kToolSubGamepadStream = 1u << 1, // 高频手柄输入流（仅在工具显式订阅时转发）
    kToolSubHidRaw        = 1u << 2, // 原始 HID 报文流（预留）
};

// 后端白名单中的单个工具描述符
struct ToolDescriptor {
    std::string id;
    std::wstring defaultTitle;
    int defaultWidth = 760;
    int defaultHeight = 560;
    int minWidth = 480;
    int minHeight = 360;
    bool singleton = true;
    uint32_t allowedSubscriptions = kToolSubDeviceList;
};
