#pragma once

#include <cstdint>
#include "isteaminput.h"

namespace steam_input {

inline const char* SteamInputTypeName(ESteamInputType type) {
    switch (type) {
    case k_ESteamInputType_SteamController:     return "Steam Controller";
    case k_ESteamInputType_XBox360Controller:   return "Xbox 360";
    case k_ESteamInputType_XBoxOneController:   return "Xbox One / Series";
    case k_ESteamInputType_GenericGamepad:      return "Generic Gamepad";
    case k_ESteamInputType_PS3Controller:       return "PlayStation 3";
    case k_ESteamInputType_PS4Controller:       return "PlayStation 4";
    case k_ESteamInputType_PS5Controller:       return "PlayStation 5";
    case k_ESteamInputType_SwitchProController: return "Switch Pro Controller";
    case k_ESteamInputType_SwitchJoyConPair:    return "Switch Joy-Con Pair";
    case k_ESteamInputType_SwitchJoyConSingle:  return "Switch Joy-Con";
    case k_ESteamInputType_SteamDeckController: return "Steam Deck";
    case k_ESteamInputType_AppleMFiController:  return "Apple MFi";
    case k_ESteamInputType_AndroidController:   return "Android";
    case k_ESteamInputType_MobileTouch:         return "Mobile Touch";
    default:                                    return "Unknown";
    }
}

// 根据控制器类型返回其在 GetSessionInputConfigurationSettings() 中对应的启停掩码。
// 返回 k_ESteamInputConfigurationEnableType_None 表示无独立配置位。
inline uint16_t RequiredSessionConfigMask(ESteamInputType type) {
    switch (type) {
    case k_ESteamInputType_XBox360Controller:
    case k_ESteamInputType_XBoxOneController:
        return k_ESteamInputConfigurationEnableType_Xbox;
    case k_ESteamInputType_PS3Controller:
    case k_ESteamInputType_PS4Controller:
    case k_ESteamInputType_PS5Controller:
        return k_ESteamInputConfigurationEnableType_Playstation;
    case k_ESteamInputType_SwitchProController:
    case k_ESteamInputType_SwitchJoyConPair:
    case k_ESteamInputType_SwitchJoyConSingle:
        return k_ESteamInputConfigurationEnableType_Switch;
    case k_ESteamInputType_GenericGamepad:
        return k_ESteamInputConfigurationEnableType_Generic;
    default:
        return k_ESteamInputConfigurationEnableType_None;
    }
}

// Valve 原生硬件 / Steam Link 虚拟手柄始终由 Steam Input 驱动，不受外部手柄 opt-in 位控制。
inline bool IsSteamInputNativeHardware(ESteamInputType type) {
    return type == k_ESteamInputType_SteamController ||
           type == k_ESteamInputType_SteamDeckController ||
           type == k_ESteamInputType_MobileTouch;
}

// 当用户在 Steam 客户端中关闭 Steam Input（或关闭对应手柄类型支持）时，
// ISteamInput::GetConnectedControllers() 仍可能枚举到底层句柄。
// 此处结合会话配置掩码与 Remote Play 状态过滤掉实际未启用 Steam Input 的控制器。
inline bool IsControllerEnabledInSession(
    ESteamInputType type,
    uint16_t sessionConfig,
    uint32_t remotePlaySessionId) {
    if (remotePlaySessionId != 0 || IsSteamInputNativeHardware(type)) {
        return true;
    }
    const uint16_t requiredMask = RequiredSessionConfigMask(type);
    if (requiredMask != k_ESteamInputConfigurationEnableType_None) {
        return (sessionConfig & requiredMask) != 0;
    }
    return sessionConfig != k_ESteamInputConfigurationEnableType_None;
}

} // namespace steam_input
