#pragma once
#include "mapping/GamepadProfile.h"
#include <Windows.h>
#include <hidpi.h>
#include <string>
#include <vector>

class IHidProtocolHandler;

struct MappingContext {
    GUID containerId = GUID_NULL;
    DWORD vendorId = 0;
    DWORD productId = 0;
    const std::vector<HIDP_VALUE_CAPS>& axisCaps;
    bool& isXInputIG;
    bool& isGInputIG;
    const std::string& driverFriendlyName;
    IHidProtocolHandler* protocolHandler = nullptr;
};

// 用户可选的映射识别模式
enum class MappingMode {
    Auto,               // 默认优先级自动适配：ProtocolHandler -> GameInput -> XInputIG -> GenericHID
    ProtocolHandler,    // 强制使用协议处理器 (Switch Pro, DS4/5 等专用协议)
    PlayStation,        // 强制使用 PlayStation HID 通用布局 (优先级0的纯硬编码)
    GameInput,          // 强制使用 GameInput 辅助映射
    XInputIG,           // 强制使用 Xbox XInput IG 布局
    GenericHID          // 强制走底层 HID Semantic 语义识别
};

class IMappingStrategy {
public:
    virtual ~IMappingStrategy() = default;
    
    // 在 profile 中填入映射数据，如果映射成功返回 true
    virtual bool BuildProfile(const MappingContext& ctx, ControllerProfile& profile) = 0;

    // 获取策略名称
    virtual std::string GetName() const = 0;
};

class MappingStrategyFactory {
public:
    // 执行指定的映射模式。如果模式为 Auto，则按顺序尝试策略直到一个成功。
    // outMessage 用于记录日志输出信息。
    static bool BuildProfile(MappingMode mode, const MappingContext& ctx, ControllerProfile& profile, std::string& outMessage);
};
