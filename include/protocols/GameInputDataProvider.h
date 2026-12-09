#pragma once
#include "IDataProvider.h"
#include "GamepadHID.h"  // For StickSample
#include "TriggerSampleRing.h"
#include "protocols/HighFrequencyPoller.h"
#include "protocols/ProviderAcquisitionMode.h"
#include <guiddef.h>
#include <deque>
#include <string>
#include <mutex>
#include <cstdint>

// Include GameInput types for callback token
#include "../packages/Microsoft.GameInput.3.2.138/native/include/GameInput.h"

// ═══════════════════════════════════════════════════════════════
// GameInputDataProvider — 通过 GameInput API 全量读取手柄状态
// ═══════════════════════════════════════════════════════════════
// 当用户将数据源切换为 "GameInput" 时，DataPipeline 不再从 HID 读取数据，
// 而是委托此类通过 GameInput API 获取完整的按钮、摇杆、扳机信息。
// 与 SteamInputDataProvider 对称，各自负责独立的回报率和轨迹统计。
//
// 支持两种采集模式（用户可切换）：
// - Polling:  独立后台线程以 0.1ms (10000Hz) 间隔轮询 GameInput API
// - Callback: 通过 GameInput RegisterReadingCallback 事件驱动，并直接消费回调里的 reading

class GameInputPoller : public HighFrequencyPoller {
public:
    ~GameInputPoller() override;

    void SetTarget(const GUID& containerId, const std::string& deviceName);
    void GetLatestState(float& lx, float& ly, float& rx, float& ry,
                       float& triggerL, float& triggerR, uint32_t& buttons,
                       std::deque<StickSample>& leftBuffer, std::deque<StickSample>& rightBuffer,
                       double& reportRate, double& jitter, double& latency);
    void ResetState();

    /** 取走本次推送周期内累计的逐报文扳机样本（Polling 模式） */
    void ExtractTriggerBatches(TriggerSampleBatch& left, TriggerSampleBatch& right);

    // ─── 延迟记录接口 ────────────────────────────────────────
    void SetLatencyRecording(bool enabled) { m_stats.SetLatencyRecording(enabled); }
    bool IsLatencyRecording() const { return m_stats.IsLatencyRecording(); }
    void SetOnlyOnStickChange(bool enabled) { m_stats.SetOnlyOnStickChange(enabled); }
    bool GetOnlyOnStickChange() const { return m_stats.GetOnlyOnStickChange(); }
    void SetStatsOnlyRawLatency(bool enabled) { m_stats.SetStatsOnlyRawLatency(enabled); }
    bool GetStatsOnlyRawLatency() const { return m_stats.GetStatsOnlyRawLatency(); }
    void ClearLatencySamples() { m_stats.ClearLatencySamples(); }
    std::deque<LatencySample> ExtractLatencySamples() { return m_stats.ExtractLatencySamples(); }
    void SetLatencyAlgorithm(LatencyAlgorithm algo) { m_stats.SetLatencyAlgorithm(algo); }

protected:
    bool Poll() override;

private:
    std::mutex m_mutex;
    GUID m_containerId = GUID_NULL;
    std::string m_deviceName;

    // 轮询线程内部状态
    float m_lx = 0, m_ly = 0, m_rx = 0, m_ry = 0;
    float m_triggerL = 0, m_triggerR = 0;
    uint32_t m_buttons = 0;

    // 用于 onlyOnStickChange 检测和 reading identity 去重
    float m_lastLX = 0, m_lastLY = 0, m_lastRX = 0, m_lastRY = 0;
    GameInput::v3::IGameInputReading* m_lastReadingIdentity = nullptr;

    std::deque<StickSample> m_leftBuffer;
    std::deque<StickSample> m_rightBuffer;

    // 逐报文扳机采样：一次新的 reading = 一个样本
    TriggerSampleRing m_triggerSamplesL;
    TriggerSampleRing m_triggerSamplesR;

    PollingStatsTracker m_stats;

    void ClearLastReadingIdentityLocked();
};

class GameInputDataProvider : public IDataProvider {
public:
    GameInputDataProvider();
    ~GameInputDataProvider() override;

    // 设置目标设备并根据当前采集模式启动数据采集
    void SetActiveDevice(const GUID& containerId, const std::string& deviceName = "");

    // 停止当前采集（Polling 线程或 Callback 注册）
    void StopPolling();

    // 设置轮询间隔（微秒），仅 Polling 模式生效
    // 例如：100us = 0.1ms = 10000Hz, 1000us = 1ms = 1000Hz
    void SetPollingInterval(uint32_t intervalUs);

    // 获取当前轮询间隔（微秒）
    uint32_t GetPollingInterval() const;

    // ─── 采集模式切换 ────────────────────────────────────────
    void SetAcquisitionMode(ProviderAcquisitionMode mode);
    ProviderAcquisitionMode GetAcquisitionMode() const;

    // IDataProvider 接口
    std::string GetStateJSON() override;
    bool HasData() const override;
    std::string GetName() const override { return "GameInput"; }

    // 延迟记录接口
    void SetLatencyRecording(bool recording) override;
    bool IsLatencyRecording() const override;
    void SetOnlyOnStickChange(bool enabled) override;
    bool GetOnlyOnStickChange() const override;
    void ClearLatencyHistory() override;
    void SetLatencyAlgorithm(LatencyAlgorithm algo) override;

    // ─── Stats-Only 模式接口 ──────────────────────────────────
    void SetStatsOnlyMode(bool enabled);
    bool IsStatsOnlyMode() const;
    void SetStatsOnlyRawLatency(bool enabled);
    std::string GetStatsOnlyJSON();

    void Reset();

private:
    // ─── Callback 模式内部方法 ────────────────────────────────
    void StartCallback();
    void StopCallback();
    void ConsumeReading(GameInput::v3::IGameInputReading* reading);

    static void CALLBACK OnReadingCallback(
        _In_ GameInput::v3::GameInputCallbackToken callbackToken,
        _In_ void* context,
        _In_ GameInput::v3::IGameInputReading* reading);

    // 从 reading 中提取状态并更新内部缓冲区（回调线程调用）
    void ProcessReading(GameInput::v3::IGameInputReading* reading);

    mutable std::mutex m_mutex;
    GameInputPoller m_poller;
    ProviderAcquisitionMode m_acquisitionMode = ProviderAcquisitionMode::Callback;

    // Callback 模式状态
    GameInput::v3::GameInputCallbackToken m_readingToken = 0;
    GUID m_containerId = GUID_NULL;
    uint64_t m_gameInputRuntimeGeneration = 0;

    // 回调模式的 PollingStatsTracker（Polling 模式用 Poller 内部的）
    PollingStatsTracker m_callbackStats;

    // 实时状态数据（从轮询线程或回调同步）
    float m_lx = 0, m_ly = 0, m_rx = 0, m_ry = 0;
    float m_triggerL = 0, m_triggerR = 0;
    uint32_t m_buttons = 0;
    std::string m_deviceName;
    bool m_hasData = false;

    // 轨迹缓冲
    std::deque<StickSample> m_leftBuffer;
    std::deque<StickSample> m_rightBuffer;

    // 逐报文扳机采样（Callback 模式：每次回调消费到的 reading = 一个样本）
    TriggerSampleRing m_triggerSamplesL;
    TriggerSampleRing m_triggerSamplesR;

    // 用于 onlyOnStickChange 检测与 callback 侧 reading identity 去重
    float m_lastLX = 0, m_lastLY = 0, m_lastRX = 0, m_lastRY = 0;
    GameInput::v3::IGameInputReading* m_lastReadingIdentity = nullptr;

    // Stats-Only 模式标志
    bool m_statsOnlyMode = false;
    bool m_statsOnlyRawLatency = true;  // 默认使用原始间隔模式

    void ClearLastReadingIdentityLocked();
};
