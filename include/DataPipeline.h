#pragma once
#include "DeviceFeatures.h"
#include <string>
#include <cstdint>
#include <memory>
#include <guiddef.h>
#include "DataSource.h"
#include "AdaptiveTrigger.h"
#include "protocols/ProviderAcquisitionMode.h"

class GamepadManager;
class OverlayServer;
class IGamepad;
class GameInputDataProvider;
class XInputDataProvider;
enum class LatencyAlgorithm;

#ifdef CM_STEAM_BUILD
class SteamInputDataProvider;
#endif

// 手柄数据推送管线：负责采集状态、序列化 JSON、推送 WebView2 与 SSE。
class DataPipeline {
public:
    static DataPipeline& Get();

    void Initialize(GamepadManager* gm, OverlayServer* overlay);

    // 核心数据推送（由 WM_TIMER 或高频模式下的 WM_INPUT 调用）
    void FlushGamepadData();

    // 高频 IMU 推流（通常 250Hz - 1000Hz）
    void FlushIMUData();

    // 设备列表与 Steam 状态推送（在设备列表变化或前端连接时触发）
    void PushDeviceListToFrontend();
    void PostSteamStatus();

    // 推送与 IMU 流配置
    void SetRealtimePush(bool enabled) { m_realtimePush = enabled; }
    bool IsRealtimePush() const { return m_realtimePush; }

    void SetImuStreaming(bool enabled) {
        m_imuStreamingEnabled = enabled;
    }
    bool IsImuStreamingEnabled() const { return m_imuStreamingEnabled; }

    // 扳机联动与震动控制
    void SetTriggerLinkage(bool enabled) { m_triggerLinkage = enabled; }
    bool GetTriggerLinkage() const { return m_triggerLinkage; }
    void UpdateTriggerLinkageState(float left, float right);
    // 手动回放可独立指定四路强度；显式的扳机 0 表示静默，绝不回退为主电机镜像。
    void UpdateManualRumble(float left, float right, float triggerL, float triggerR);
    void SetRumbleChannels(bool gripEnabled, bool triggerEnabled);
    bool IsRumbleGripEnabled() const { return m_rumbleGripEnabled; }
    bool IsRumbleTriggerEnabled() const { return m_rumbleTriggerEnabled; }
    bool CanCalibrateGyro() const { return m_activeDeviceFeatures.gyroCalibration; }

    void SetVibration(IGamepad* active, float left, float right, float triggerL = 0, float triggerR = 0) {
        InternalSetVibration(active, left, right, triggerL, triggerR);
    }
    void StopAllVibration();
    bool IsRumbleSessionCurrent(const std::string& session);
    // 环境检查仅在手动报告或 UI 定时器中运行，采集路径只记录轻量故障快照。
    std::string GetRumbleDiagnosticsJSON();
    void FlushRumbleDiagnostics();
    void FlushGameInputRecovery();

    void SetAutoSelectDone(bool v) { m_autoSelectDone = v; }
    bool IsAutoSelectDone() const { return m_autoSelectDone; }

    void SetLightBar(uint8_t r, uint8_t g, uint8_t b);
    void SetPlayerLED(uint8_t mask);
    void SetAdaptiveTrigger(bool isRight, const struct AdaptiveTriggerEffect& effect);

    // 数据源控制（全局 Steam 模式保留为向后兼容，优先以 per-device DataSource 为准）
    void SetSteamInputDataMode(bool enabled) { m_steamInputDataMode = enabled; }
    bool GetSteamInputDataMode() const { return m_steamInputDataMode; }

    // 扩展输入轮询间隔控制（当前供 GameInput 与 XInput 轮询线程复用）
    void SetGameInputPollingInterval(uint32_t intervalUs);
    uint32_t GetGameInputPollingInterval() const;

    // GameInput 采集模式切换（Polling / Callback）
    void SetGameInputAcquisitionMode(ProviderAcquisitionMode mode);
    ProviderAcquisitionMode GetGameInputAcquisitionMode() const;

    // GameInput Stats-Only 模式控制
    void SetGameInputStatsOnlyMode(bool enabled);
    void SetGameInputStatsOnlyRawLatency(bool enabled);
    void SetActiveSourceRawLatency(bool enabled);

    // 延迟记录控制（支持所有数据源）
    void SetLatencyRecording(bool recording);
    void SetLatencyOnlyOnStickChange(bool enabled);
    void ClearLatencyHistory();
    void SetLatencyAlgorithm(LatencyAlgorithm algo);

private:
    DataPipeline() = default;

    // Helper for trigger linkage vibration
    void InternalSetVibration(IGamepad* active, float left, float right, float triggerL = 0, float triggerR = 0);
    void TickManualRumbleKeepAlive(const std::shared_ptr<IGamepad>& active, uint64_t nowMs);
    void SyncRumbleTarget(const std::shared_ptr<IGamepad>& active);
    void ResetRumbleOutput();
    void PublishRumbleSession();
    void RecordRumbleFailure(IGamepad* active, float left, float right, float triggerL, float triggerR);

    GamepadManager* m_gamepadManager = nullptr;
    OverlayServer*  m_overlayServer = nullptr;

    bool m_realtimePush = false;
    // IMU 状态控制
    bool m_imuStreamingEnabled = false;

    // Trigger linkage vibration state
    bool  m_triggerLinkage = false;
    bool  m_rumbleGripEnabled = true;
    bool  m_rumbleTriggerEnabled = true;
    DeviceFeatures m_activeDeviceFeatures;
    float m_lastVibLeft = 0.0f;
    float m_lastVibRight = 0.0f;
    // 独立扳机震动通道（Xbox One / Series impulse trigger）。
    // 完整通道通过 GameInput 或 SteamInput 输出。
    float m_lastVibTriggerL = 0.0f;
    float m_lastVibTriggerR = 0.0f;
    uint64_t m_lastVibTime = 0; // Last time (ms) a vibration command was sent
    // 会话只属于一个连接实例，不能随 GetActiveDevice() 的自动回退迁移。
    std::weak_ptr<IGamepad> m_rumbleDevice;
    bool m_rumbleTargetConnected = false;
    GUID m_rumbleContainerId = {};
    uint64_t m_rumbleGameInputGeneration = 0;
    uint64_t m_rumbleSteamHandle = 0;
    int m_rumbleXInputIndex = -1;
    uint64_t m_rumbleSession = 0;
    bool m_rumbleWarningLogged = false;
    bool m_rumbleUsedDirect = false;
    uint64_t m_lastRumbleTargetCheck = 0;
    uint64_t m_lastGameInputRecoveryCheckMs = 0;
    struct RumbleFailure {
        uint64_t timestampMs = 0;
        uint64_t session = 0;
        uint64_t expectedGeneration = 0;
        GUID containerId = {};
        uint16_t vendorId = 0;
        uint16_t productId = 0;
        int xinputIndex = -1;
        bool windowActive = false;
        bool unified = false;
        bool assists = false;
        bool gameInputOutputAllowed = false;
        DataSource source = DataSource::Auto;
        float left = 0, right = 0, triggerL = 0, triggerR = 0;
    } m_lastRumbleFailure;
    bool m_rumbleDiagnosticsPending = false;
    unsigned m_rumbleDiagnosticFollowups = 0;
    uint64_t m_lastRumbleDiagnosticsMs = 0;
    uint64_t m_rumbleFailureCount = 0;
    uint64_t m_rejectedRumbleSessionCount = 0;
    uint64_t m_lastRejectedRumbleLogMs = 0;

    bool m_autoSelectDone = false;

    // Data source providers
    bool m_steamInputDataMode = false;
    std::unique_ptr<XInputDataProvider> m_xinputProvider;
    std::unique_ptr<GameInputDataProvider> m_gameInputProvider;
#ifdef CM_STEAM_BUILD
    std::unique_ptr<SteamInputDataProvider> m_steamProvider;
#endif

    // SteamInput toast throttling timestamp (ms, monotonic process lifetime).
    uint64_t m_lastSteamActionToastMs = 0;
};
