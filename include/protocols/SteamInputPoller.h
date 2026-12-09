#pragma once
#ifdef CM_STEAM_BUILD
#include "protocols/HighFrequencyPoller.h"
#include "ISteamService.h"
#include "GamepadHID.h" // For StickSample
#include "IDataProvider.h"
#include "TriggerSampleRing.h"
#include <mutex>
#include <deque>
#include <functional>
#include <cstdint>

// SteamInputPoller：在独立线程中以 ~1ms 间隔高频轮询 Steam Input 状态，
// 通过 MutexLocker 回调安全获取 SteamServiceImpl::m_mutex。

class SteamInputPoller : public HighFrequencyPoller {
public:
    using MutexLocker = std::function<std::unique_lock<std::mutex>()>;

    SteamInputPoller(MutexLocker locker, const SteamActionHandleSnapshot& handles);
    ~SteamInputPoller() override;

    void SetTargetHandle(uint64_t handle);
    void ClearTarget();

    // 将累积的状态转移到调用方（移动语义）
    void GetLatestState(float& lx, float& ly, float& rx, float& ry,
                        float& triggerL, float& triggerR, uint32_t& buttons,
                        std::deque<StickSample>& leftBuffer,
                        std::deque<StickSample>& rightBuffer,
                        double& reportRate, double& jitter, double& latency,
                        SteamMotionData& motion);

    void ResetState();

    /** 取走本次推送周期内累计的逐报文扳机样本（Steam 无报文身份，按值变化计） */
    void ExtractTriggerBatches(TriggerSampleBatch& left, TriggerSampleBatch& right);

    // 延迟记录接口 — 直接委托给 m_stats
    void SetLatencyRecording(bool enabled) { m_stats.SetLatencyRecording(enabled); }
    bool IsLatencyRecording() const { return m_stats.IsLatencyRecording(); }
    void SetOnlyOnStickChange(bool enabled) { m_stats.SetOnlyOnStickChange(enabled); }
    bool GetOnlyOnStickChange() const { return m_stats.GetOnlyOnStickChange(); }
    void ClearLatencySamples() { m_stats.ClearLatencySamples(); }
    std::deque<LatencySample> ExtractLatencySamples() { return m_stats.ExtractLatencySamples(); }
    void SetLatencyAlgorithm(LatencyAlgorithm algo) { m_stats.SetLatencyAlgorithm(algo); }

protected:
    bool Poll() override;

private:
    void ClearTriggerSamplesLocked();

    MutexLocker m_locker;
    SteamActionHandleSnapshot m_handles;

    mutable std::mutex m_mutex;
    uint64_t m_targetHandle = 0;

    // 当前状态
    float m_lx = 0, m_ly = 0, m_rx = 0, m_ry = 0;
    float m_triggerL = 0, m_triggerR = 0;
    uint32_t m_buttons = 0;

    // 去重 / 变化检测
    float m_lastLX = 0, m_lastLY = 0, m_lastRX = 0, m_lastRY = 0;
    uint32_t m_lastButtons = 0;

    // 逐报文扳机采样：Steam Input 不暴露报文序号，只在数值变化时计入一个样本
    TriggerSampleRing m_triggerSamplesL;
    TriggerSampleRing m_triggerSamplesR;
    uint8_t m_lastTriggerSampleL = 0;
    uint8_t m_lastTriggerSampleR = 0;
    bool m_hasTriggerSample = false;

    // 轨迹缓冲
    std::deque<StickSample> m_leftBuffer;
    std::deque<StickSample> m_rightBuffer;

    // IMU
    SteamMotionData m_latestMotion;

    // 统计
    PollingStatsTracker m_stats;
};
#endif // CM_STEAM_BUILD
