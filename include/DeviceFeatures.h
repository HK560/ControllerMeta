#pragma once
#include "IGamepad.h"
#include <optional>

// 低频设备列表使用的路由事实，不在采集热路径中探测能力。
struct DeviceFeatureContext {
    GamepadProtocol protocol = GamepadProtocol::HID;
    DataSource source = DataSource::Auto;
    bool nativeRumble = false;
    bool nativeMotion = false;
    bool nativeAdaptiveTriggers = false;
    bool xinputOutput = false;
    bool gameInputOutput = false;
    bool gameInputRuntimeUnsupported = false;
    bool gameInputEndpoint = false;
    unsigned gameInputMotors = 0;
    bool gameInputMotion = false;
    bool xboxLayout = false;
    bool steamOutput = false;
    bool steamMotion = false;
};

struct DeviceFeatures {
    // nullopt 表示接口可调用，但无法确认实体马达；不能误报为已确认支持。
    std::optional<bool> gripRumble = false;
    std::optional<bool> leftTriggerRumble = false;
    std::optional<bool> rightTriggerRumble = false;
    bool adaptiveTriggers = false;
    bool motion = false;
    bool gyroCalibration = false;
    bool statsOnly = false;
    bool rawLatency = false;
    const char* rumbleReason = "protocol";
};

inline DeviceFeatures ResolveDeviceFeatures(const DeviceFeatureContext& context) {
    DeviceFeatures features;
    if (context.steamOutput) {
        features.gripRumble = std::nullopt;
        features.leftTriggerRumble = std::nullopt;
        features.rightTriggerRumble = std::nullopt;
        features.rumbleReason = "unconfirmed";
    } else {
        const bool gameInputRumble = context.gameInputOutput && context.gameInputEndpoint && context.gameInputMotors != 0;
        features.gripRumble = context.nativeRumble ||
            (gameInputRumble ? (context.gameInputMotors & 3) != 0 : context.xinputOutput);
        features.leftTriggerRumble = gameInputRumble && (context.gameInputMotors & 4) != 0;
        features.rightTriggerRumble = gameInputRumble && (context.gameInputMotors & 8) != 0;
        // 显式走 GameInput 路径，或在统一识别的默认 Auto 模式下连接了 Xbox 布局手柄时，
        // 运行库缺失/过旧可以直接解释为何独立扳机马达不可用；其他非 Xbox 普通两马达手柄不受打扰。
        const bool gameInputRumbleRoute = context.gameInputOutput &&
            (context.source == DataSource::GameInput ||
             context.protocol == GamepadProtocol::GameInput ||
             (context.source == DataSource::Auto && context.xboxLayout));
        if (gameInputRumbleRoute && context.gameInputRuntimeUnsupported) {
            // 握把可能仍可经 XInput 输出；保留原因用于解释扳机马达为何不可用。
            features.rumbleReason = "gameinput_runtime_unsupported";
        } else if (*features.gripRumble || *features.leftTriggerRumble || *features.rightTriggerRumble) {
            features.rumbleReason = "";
        } else if (context.gameInputOutput) {
            features.rumbleReason = context.gameInputEndpoint ? "not_reported" : "no_endpoint";
        } else if (context.protocol == GamepadProtocol::DirectInput) {
            features.rumbleReason = "not_implemented";
        }
    }
    features.adaptiveTriggers = context.nativeAdaptiveTriggers;
    const bool steamSource = context.source == DataSource::SteamInput;
    const bool gameInputSource = context.source == DataSource::GameInput;
    const bool nativeMotionActive = context.nativeMotion && !steamSource && !(gameInputSource && context.gameInputMotion);
    features.motion = steamSource ? context.steamMotion :
        (nativeMotionActive || (gameInputSource && context.gameInputMotion));
    features.gyroCalibration = nativeMotionActive && context.protocol == GamepadProtocol::HID;
    features.statsOnly = gameInputSource ||
        (context.source == DataSource::Auto && context.protocol == GamepadProtocol::HID);
    features.rawLatency = features.statsOnly || context.source == DataSource::XInput;
    return features;
}
