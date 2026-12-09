#include "IDataProvider.h"
#include <cmath>
#include <vector>
#include <algorithm>

void PollingStatsTracker::RecordTimestamp(uint64_t timestampUs) {
    std::lock_guard<std::mutex> lock(m_mutex);

    // Prevent zero or negative intervals
    if (!m_timestamps.empty() && timestampUs <= m_timestamps.back()) {
        return;
    }

    m_timestamps.push_back(timestampUs);
    if (m_timestamps.size() > m_windowSize) {
        m_timestamps.pop_front();
    }

    // Incremental update for rate
    m_intervalCount++;
    if (m_timestamps.size() >= 2) {
        double intervalUs = static_cast<double>(
            m_timestamps.back() - m_timestamps[m_timestamps.size() - 2]);
        m_intervalSum += intervalUs;
    }

    // Recalculate stats every 16 samples or when window is small
    if (m_intervalCount >= 16 && m_timestamps.size() >= 2) {
        double avgIntervalUs = m_intervalSum / m_intervalCount;
        
        if (m_algorithm == LatencyAlgorithm::Legacy) {
            CalculateStats_Legacy(avgIntervalUs);
        } else {
            CalculateStats_Decent();
        }

        m_intervalSum = 0;
        m_intervalCount = 0;
    }
}

void PollingStatsTracker::CalculateStats_Legacy(double avgIntervalUs) {
    m_cachedReportRate = (avgIntervalUs > 0) ? 1'000'000.0 / avgIntervalUs : 0;
    m_cachedLatency = avgIntervalUs / 1000.0; // us → ms

    // Jitter: mean absolute deviation from average
    if (m_timestamps.size() >= 3) {
        double sumDiff = 0;
        int count = 0;
        for (size_t i = 1; i < m_timestamps.size(); ++i) {
            double interval = static_cast<double>(m_timestamps[i] - m_timestamps[i - 1]);
            sumDiff += std::abs(interval - avgIntervalUs);
            count++;
        }
        m_cachedJitter = (count > 0) ? (sumDiff / count) / 1000.0 : 0; // ms
    }
}

void PollingStatsTracker::CalculateStats_Decent() {
    if (m_timestamps.size() < 3) return;

    std::vector<double> intervals;
    intervals.reserve(m_timestamps.size() - 1);
    for (size_t i = 1; i < m_timestamps.size(); ++i) {
        intervals.push_back(static_cast<double>(m_timestamps[i] - m_timestamps[i - 1]));
    }

    // 1. Calculate Median Interval (for Latency and Rate)
    size_t n = intervals.size();
    auto median_it = intervals.begin() + n / 2;
    std::nth_element(intervals.begin(), median_it, intervals.end());
    double medianIntervalUs = *median_it;

    if (n % 2 == 0) {
        auto max_it = std::max_element(intervals.begin(), median_it);
        medianIntervalUs = (medianIntervalUs + *max_it) / 2.0;
    }

    m_cachedReportRate = (medianIntervalUs > 0) ? 1'000'000.0 / medianIntervalUs : 0;
    m_cachedLatency = medianIntervalUs / 1000.0; // us → ms

    // 2. Calculate Jitter using Median Absolute Deviation (MAD)
    std::vector<double> deviations;
    deviations.reserve(n);
    for (double val : intervals) {
        deviations.push_back(std::abs(val - medianIntervalUs));
    }

    auto mad_it = deviations.begin() + n / 2;
    std::nth_element(deviations.begin(), mad_it, deviations.end());
    double madUs = *mad_it;

    if (n % 2 == 0) {
        auto max_it = std::max_element(deviations.begin(), mad_it);
        madUs = (madUs + *max_it) / 2.0;
    }

    // Convert to ms and apply scale factor 1.4826 for normal distribution consistency
    m_cachedJitter = (madUs * 1.4826) / 1000.0;
}

double PollingStatsTracker::CalcReportRate() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_timestamps.size() < 2) return 0;
    double span = static_cast<double>(m_timestamps.back() - m_timestamps.front());
    if (span <= 0) return 0;
    return (m_timestamps.size() - 1) * 1'000'000.0 / span;
}

void PollingStatsTracker::Reset() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_timestamps.clear();
    m_cachedReportRate = 0;
    m_cachedJitter = 0;
    m_cachedLatency = 0;
    m_intervalSum = 0;
    m_intervalCount = 0;
    m_latencySamples.clear();
}

// ─── 延迟样本记录实现 ───────────────────────────────────────

void PollingStatsTracker::SetLatencyRecording(bool enabled) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_latencyRecording = enabled;
}

bool PollingStatsTracker::IsLatencyRecording() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_latencyRecording;
}

void PollingStatsTracker::SetOnlyOnStickChange(bool enabled) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_onlyOnStickChange = enabled;
}

bool PollingStatsTracker::GetOnlyOnStickChange() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_onlyOnStickChange;
}

void PollingStatsTracker::SetStatsOnlyRawLatency(bool enabled) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_statsOnlyRawLatency = enabled;
}

bool PollingStatsTracker::GetStatsOnlyRawLatency() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_statsOnlyRawLatency;
}

void PollingStatsTracker::RecordLatencySample(uint64_t timestampUs, double intervalMs, bool stickChanged) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_latencyRecording) return;

    // onlyOnStickChange 模式：仅在摇杆变化时记录
    if (m_onlyOnStickChange && !stickChanged) return;

    // 队列满时丢弃最旧的样本
    if (m_latencySamples.size() >= MAX_LATENCY_SAMPLES) {
        m_latencySamples.pop_front();
    }

    // Raw mode records physical packet-to-packet intervals; standard mode keeps
    // using the smoothed interval passed from the caller.
    double sampleMs = intervalMs;
    if (m_statsOnlyRawLatency && m_timestamps.size() >= 2) {
        const uint64_t latest = m_timestamps.back();
        const uint64_t previous = m_timestamps[m_timestamps.size() - 2];
        if (latest > previous) {
            sampleMs = static_cast<double>(latest - previous) / 1000.0;
        }
    }

    m_latencySamples.push_back({ timestampUs, sampleMs });
}

std::deque<LatencySample> PollingStatsTracker::ExtractLatencySamples() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::move(m_latencySamples);  // 移动语义，避免拷贝
}

void PollingStatsTracker::ClearLatencySamples() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_latencySamples.clear();
}

void PollingStatsTracker::SetLatencyAlgorithm(LatencyAlgorithm algo) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_algorithm = algo;
}

LatencyAlgorithm PollingStatsTracker::GetLatencyAlgorithm() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_algorithm;
}

