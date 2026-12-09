#pragma once
#ifdef CM_STEAM_BUILD
#include <cstdint>
#include <memory>
#include <string>
#include <mutex>
#include "IDataProvider.h"
#include "ISteamService.h" // For SteamMotionData
#include "protocols/SteamInputPoller.h"

// ═══════════════════════════════════════════════════════════════
// SteamInputDataProvider — 高频轮询 SteamInput 数据并生成独立统计信息
// ═══════════════════════════════════════════════════════════════
// 内部持有 SteamInputPoller（HighFrequencyPoller 子类），以 ~1ms 间隔
// 在后台线程中调用 RunFrame() + 读取 Action 状态。
// 主线程通过 GetStateJSON() 拉取累积的样本并序列化为 JSON。

class SteamInputDataProvider : public IDataProvider {
public:
    SteamInputDataProvider() = default;
    ~SteamInputDataProvider() override;

    // 设置目标 Steam 控制器并启动高频轮询（幂等：同一 handle 不重复启动）
    void SetActiveDevice(uint64_t steamHandle);

    // 停止轮询
    void StopPolling();

    // 轮询间隔（微秒）
    void SetPollingInterval(uint32_t intervalUs);
    uint32_t GetPollingInterval() const;

    // 获取最新的 IMU 运动数据（由轮询线程缓存）
    SteamMotionData GetLatestMotionData();

    // IDataProvider 接口
    std::string GetStateJSON() override;
    bool HasData() const override;
    std::string GetName() const override { return "SteamInput"; }

    // 延迟记录接口
    void SetLatencyRecording(bool recording) override;
    bool IsLatencyRecording() const override;
    void SetOnlyOnStickChange(bool enabled) override;
    bool GetOnlyOnStickChange() const override;
    void ClearLatencyHistory() override;
    void SetLatencyAlgorithm(LatencyAlgorithm algo) override;

    void Reset();

private:
    void EnsurePollerCreated();

    mutable std::mutex m_mutex;
    std::unique_ptr<SteamInputPoller> m_poller;
    uint64_t m_activeHandle = 0;
    uint32_t m_pollingIntervalUs = 1000; // 默认 1ms = 1000Hz
    bool m_hasData = false;
};
#endif // CM_STEAM_BUILD
