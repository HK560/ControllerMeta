#pragma once

#include <windows.h>
#include <vector>
#include <mutex>
#include <map>
#include <cstdint>
#include <string>
#include <future>
#include <shared_mutex>

// Include GameInput from the package directory
#include "../packages/Microsoft.GameInput.3.2.138/native/include/GameInput.h"

// GameInputHelper: 封装 Microsoft GameInput API
// 用于在 HID 之上获取更精准的输入数据（特别是独立的 LT/RT 扳机值，解决 HID "合轴"限制）。
class GameInputHelper {
public:
    static GameInputHelper& Instance();

    // 初始化 GameInput 子系统
    bool Initialize();
    // 释放资源
    void Shutdown();
    // 轮询（如果某些平台需要手动泵送消息）
    void Update();

    // 向指定容器 ID 的设备发送震动指令（支持触发器马达震动）。
    bool SetRumble(const GUID& containerId, float lowFreq, float highFreq, float leftTrigger = 0, float rightTrigger = 0,
                   uint64_t expectedGeneration = 0);
    // 返回唯一震动端点的连接代次；0 表示不存在或同一容器内端点仍有歧义。
    uint64_t GetRumbleGeneration(const GUID& containerId);
    // 端点集合变化次数；用于在异步枚举补全后刷新设备能力，而不是等待用户切换协议。
    uint64_t GetDeviceSetGeneration() const;
    // 查询唯一输出端点的能力；不发送试探震动。
    bool GetRumbleCapabilities(const GUID& containerId, unsigned& motors);
    // GameInputCreate 返回运行库缺失或接口不兼容错误（如 E_NOINTERFACE、ERROR_FILE_NOT_FOUND）时，重建实例无法修复。
    bool IsRuntimeUnsupported() const;
    bool HasMotion(const GUID& containerId) const;
    // 按需导出枚举、身份和端点选择结果；不发送测试输出。
    std::string GetDiagnosticsJSON(const GUID& containerId);
    // 当前 IGameInput 实例代次；重建后变化，供回调令牌持有者重新绑定。
    uint64_t GetRuntimeGeneration();

    // 当已知物理目标存在、但 GameInput 尚未枚举到其端点时，启动一次受控重建。
    // 只做轻量判定与后台调度，不会在采集热路径内阻塞。
    void EnsureDeviceAvailable(const GUID& containerId);

    // 获取指定设备的原始扳机值（0.0 - 1.0）。
    bool GetTriggers(const GUID& containerId, float& outLT, float& outRT);
    
    // 获取指定设备的完整 Gamepad 状态。
    bool GetGamepadState(const GUID& containerId, GameInput::v3::GameInputGamepadState& outState);

    struct DeviceSnapshot {
        std::string id;
        std::string displayName;
        std::string pnpPath;
        GUID containerId = GUID_NULL;
        uint16_t vendorId = 0;
        uint16_t productId = 0;
        uint16_t revisionNumber = 0;
        GameInput::v3::GameInputKind supportedInput = GameInput::v3::GameInputKindUnknown;
        GameInput::v3::GameInputRumbleMotors supportedRumbleMotors = GameInput::v3::GameInputRumbleNone;
    };

    std::vector<DeviceSnapshot> GetDeviceSnapshots() const;

    struct NormalizedState {
        GameInput::v3::GameInputKind sourceKind = GameInput::v3::GameInputKindUnknown;
        bool usedControllerFallback = false;
        float leftThumbstickX = 0.0f;
        float leftThumbstickY = 0.0f;
        float rightThumbstickX = 0.0f;
        float rightThumbstickY = 0.0f;
        float leftTrigger = 0.0f;
        float rightTrigger = 0.0f;
        uint32_t buttons = 0;
    };

    bool GetCurrentState(const GUID& containerId, NormalizedState& outState);
    bool GetStateFromReading(const GUID& containerId, GameInput::v3::IGameInputReading* reading, NormalizedState& outState);
    bool GetCurrentReading(
        const GUID& containerId,
        GameInput::v3::GameInputKind inputKind,
        GameInput::v3::IGameInputReading** outReading);
    bool GetNextReading(
        const GUID& containerId,
        GameInput::v3::GameInputKind inputKind,
        GameInput::v3::IGameInputReading* referenceReading,
        GameInput::v3::IGameInputReading** outReading);

    // 获取指定设备的所有控制器按钮状态（原始索引顺序）。
    bool GetControllerButtons(const GUID& containerId, std::vector<uint8_t>& outButtons);

    // 获取指定设备的 IMU 运动状态（如果有）
    bool GetMotionState(const GUID& containerId, GameInput::v3::GameInputSensorsState& outState);

    // 获取 Gamepad 元素（如 LeftThumbstickX）映射到的控制器索引。
    bool GetGamepadAxisMapping(const GUID& containerId, GameInput::v3::GameInputGamepadAxes axis, uint32_t& outIndex);

    // 获取 Gamepad 按钮（如 GameInputGamepadA）映射到的控制器索引。
    bool GetGamepadButtonMapping(const GUID& containerId, GameInput::v3::GameInputGamepadButtons button, uint32_t& outIndex);

    // ─── Reading Callback 支持 ────────────────────────────
    // 为指定设备注册输入 Reading 回调。当设备产生新的输入数据时触发回调。
    // 返回 true 表示注册成功，outToken 用于后续注销。
    bool RegisterReadingCallback(
        const GUID& containerId,
        GameInput::v3::GameInputKind inputKind,
        GameInput::v3::GameInputReadingCallback callback,
        void* context,
        GameInput::v3::GameInputCallbackToken* outToken,
        uint64_t expectedRuntimeGeneration,
        bool* temporarilyUnavailable = nullptr);

    // 注销之前注册的 Reading 回调。
    void UnregisterReadingCallback(
        GameInput::v3::GameInputCallbackToken token,
        uint64_t expectedRuntimeGeneration);

    // 停止所有手柄震动
    void StopAll();

    // 返回容器 ID 到 XInput 槽位索引的映射表。
    // 用于在 UI 中将同一手柄的 HID 和 XInput 条目进行逻辑关联。
    std::map<GUID, int> GetContainerToXInputMap();

    // GameInput 设备的语义标签信息：
    //   axisLabels[i]   对应原始 HID 报告中第 i 个轴（排除 Hat，与 HidP_GetValueCaps 顺序一致）
    //   buttonLabels[i] 对应 HID button usage i+1
    struct GameInputLabels {
        GameInput::v3::GameInputKind        supportedInput = GameInput::v3::GameInputKindUnknown;
        std::vector<GameInput::v3::GameInputLabel> axisLabels;
        std::vector<GameInput::v3::GameInputLabel> buttonLabels;
    };

    // 按 containerId 查找设备，填充 GameInputLabels。
    // 返回 true 且 axisLabels 非空表示成功获取 Controller 类型的轴标签。
    // 返回 true 且 axisLabels 为空但 supportedInput 含 GameInputKindGamepad 表示 Xbox 兼容型。
    bool GetLabels(const GUID& containerId, GameInputLabels& out) const;

public:
    GameInputHelper() = default;
    ~GameInputHelper();

public:
    struct ControllerAxisBinding {
        GameInput::v3::GameInputElementKind elementKind = GameInput::v3::GameInputElementKindNone;
        uint32_t index = 0;
        bool isInverted = false;
        bool fromTwoButtons = false;
        uint32_t buttonMinIndexValue = 0;
        GameInput::v3::GameInputSwitchPosition referenceDirection = GameInput::v3::GameInputSwitchCenter;
        enum class Target : uint8_t {
            LeftStickX,
            LeftStickY,
            RightStickX,
            RightStickY,
            LeftTrigger,
            RightTrigger,
        } target = Target::LeftStickX;
    };

    struct ControllerButtonBinding {
        GameInput::v3::GameInputElementKind elementKind = GameInput::v3::GameInputElementKindNone;
        uint32_t index = 0;
        bool isInverted = false;
        GameInput::v3::GameInputSwitchPosition switchPosition = GameInput::v3::GameInputSwitchCenter;
        uint32_t cmMask = 0;
    };

private:
    GameInput::v3::IGameInput* m_gameInput = nullptr;
    GameInput::v3::GameInputCallbackToken m_deviceToken = 0;

public:
    struct DeviceEntry {
        GameInput::v3::IGameInputDevice* device = nullptr;
        GUID containerId = GUID_NULL;
        uint16_t vendorId = 0;
        uint16_t productId = 0;
        // 设备支持的输入类型（连接时从 info->supportedInput 填充）
        GameInput::v3::GameInputKind supportedInput = GameInput::v3::GameInputKindUnknown;
        GameInput::v3::GameInputRumbleMotors supportedRumbleMotors = GameInput::v3::GameInputRumbleNone;
        uint64_t generation = 0;
        bool rumbleSubmitted = false;
        uint64_t rumbleSubmissionCount = 0;
        GameInput::v3::GameInputRumbleParams lastRumbleParams = {};
        // 当设备仅支持 GameInputKindController（非 Gamepad）时，记录扳机轴在
        // controllerAxisLabels 数组中的索引。-1 表示未找到 / 不适用。
        int8_t ltAxisIndex = -1;
        int8_t rtAxisIndex = -1;
        std::vector<GameInput::v3::GameInputLabel> controllerAxisLabels;
        std::vector<GameInput::v3::GameInputLabel> controllerButtonLabels;
        std::vector<GameInput::v3::GameInputControllerSwitchInfo> controllerSwitchInfo;
        std::vector<ControllerAxisBinding> axisBindings;
        std::vector<ControllerButtonBinding> buttonBindings;
    };

private:
    mutable std::mutex m_mutex;
    std::mutex m_lifecycleMutex;
    std::shared_mutex m_callbackLifecycleMutex;
    std::vector<GameInput::v3::GameInputCallbackToken> m_readingTokens;
    bool m_acceptDeviceCallbacks = false;
    std::vector<DeviceEntry> m_devices;
    uint64_t m_nextDeviceGeneration = 0;
    // 仅在端点新增/移除时递增，不随轮询变化。
    uint64_t m_deviceSetGeneration = 0;
    uint64_t m_runtimeGeneration = 0;
    HRESULT m_initializationResult = E_PENDING;
    uint64_t m_recoveryAttemptCount = 0;
    uint64_t m_recoverySuccessCount = 0;
    uint32_t m_consecutiveRecoveryFailures = 0;
    uint64_t m_lastRecoveryStartMs = 0;
    uint64_t m_recoveryCooldownUntilMs = 0;
    GUID m_recoveryTargetContainer = GUID_NULL;
    bool m_recoveryInProgress = false;
    bool m_shutdownRequested = false;
    std::future<void> m_recoveryTask;
    uint32_t m_recoveryBlockedServiceState = 0;
    uint32_t m_recoveryServiceQueryError = 0;

    DeviceEntry* FindRumbleDeviceLocked(const GUID& containerId);
    bool HasContainerEndpointLocked(const GUID& containerId) const;
    void StopAllLocked();
    void ShutdownConnection();
    void RunRecovery(GUID targetContainer);

    static void CALLBACK OnDeviceStatusChanged(
        _In_ GameInput::v3::GameInputCallbackToken callbackToken,
        _In_ void* context,
        _In_ GameInput::v3::IGameInputDevice* device,
        _In_ uint64_t timestamp,
        _In_ GameInput::v3::GameInputDeviceStatus currentStatus,
        _In_ GameInput::v3::GameInputDeviceStatus previousStatus);
};

// Global instance getter
extern GameInputHelper g_gameInputHelper;
