#pragma once
#include <string>
#include <deque>
#include <cstdint>
#include <mutex>

enum class LatencyAlgorithm {
    Legacy, // 均值 / 平均偏差
    Decent  // 中位数 / 中位数绝对偏差 (MAD)
};

// 延迟样本结构，供所有数据源共享（HID、GameInput、SteamInput）
struct LatencySample {
    uint64_t timestamp; // 微秒时间戳
    double intervalMs;  // 毫秒间隔
};

// 数据源提供者统一接口（GameInputDataProvider / SteamInputDataProvider 实现）
class IDataProvider {
public:
    virtual ~IDataProvider() = default;

    // 返回与 GamepadHID::GetStateJSON() 兼容的 JSON 字符串
    virtual std::string GetStateJSON() = 0;

    virtual bool HasData() const = 0;
    virtual std::string GetName() const = 0;

    // 延迟记录与统计算法控制
    virtual void SetLatencyRecording(bool recording) = 0;
    virtual bool IsLatencyRecording() const = 0;
    virtual void SetOnlyOnStickChange(bool enabled) = 0;
    virtual bool GetOnlyOnStickChange() const = 0;
    virtual void ClearLatencyHistory() = 0;
    virtual void SetLatencyAlgorithm(LatencyAlgorithm algo) = 0;
};

// 通用的回报率/抖动统计计算器，由 HID、GameInput、SteamInput 共享
class PollingStatsTracker {
public:
    // 记录一个新的样本时间戳（微秒）
    void RecordTimestamp(uint64_t timestampUs);

    // 计算回报率 (Hz)
    double CalcReportRate() const;

    // 计算抖动 (ms)
    double CalcJitter() const;

    // 获取缓存的回报率（用于上层读取，避免每帧重算）
    double GetCachedReportRate() const { return m_cachedReportRate; }
    double GetCachedJitter() const { return m_cachedJitter; }
    double GetCachedLatency() const { return m_cachedLatency; }

    // 清除所有记录
    void Reset();

    // 设置窗口大小
    void SetWindow(size_t n) { m_windowSize = n; }

    // 延迟样本记录接口
    void SetLatencyRecording(bool enabled);
    bool IsLatencyRecording() const;
    void SetOnlyOnStickChange(bool enabled);
    bool GetOnlyOnStickChange() const;
    void SetStatsOnlyRawLatency(bool enabled);
    bool GetStatsOnlyRawLatency() const;

    // 记录延迟样本（外部调用，传入是否发生摇杆变化）
    void RecordLatencySample(uint64_t timestampUs, double intervalMs, bool stickChanged);

    // 提取待推送的延迟样本（移动语义，避免拷贝）
    std::deque<LatencySample> ExtractLatencySamples();

    // 清除延迟样本队列
    void ClearLatencySamples();

    // 设置统计算法
    void SetLatencyAlgorithm(LatencyAlgorithm algo);
    LatencyAlgorithm GetLatencyAlgorithm() const;

private:
    void CalculateStats_Legacy(double avgIntervalUs);
    void CalculateStats_Decent();

    mutable std::mutex m_mutex;
    std::deque<uint64_t> m_timestamps;
    size_t m_windowSize = 512;

    double m_cachedReportRate = 0;
    double m_cachedJitter = 0;
    double m_cachedLatency = 0;
    double m_intervalSum = 0;
    int m_intervalCount = 0;

    // 延迟样本记录状态
    bool m_latencyRecording = false;
    bool m_onlyOnStickChange = false;
    bool m_statsOnlyRawLatency = true;
    std::deque<LatencySample> m_latencySamples;
    static constexpr size_t MAX_LATENCY_SAMPLES = 2000;

    LatencyAlgorithm m_algorithm = LatencyAlgorithm::Legacy;
};
