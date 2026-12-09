#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

#include "GamepadHID.h" // For StickSample
#include "GamepadXInput.h"
#include "IDataProvider.h"
#include "TriggerSampleRing.h"
#include "protocols/HighFrequencyPoller.h"
#include "protocols/ProviderAcquisitionMode.h"

// ═══════════════════════════════════════════════════════════════
// XInputDataProvider — 通过 XInput API 读取单个用户槽位的数据
// ═══════════════════════════════════════════════════════════════
// 该提供者面向“已配对到真实 XInput 槽位”的逻辑手柄。
// 它直接轮询 XInputGetState / XInputGetStateEx，并复用 PollingStatsTracker
// 与 StickSample 来维护：
// - samplingRate: API 轮询采样频率
// - reportRate:   基于 dwPacketNumber 变化的有效状态更新频率（尽量贴近 XInput 层输出）
// - jitter / latency / 轨迹缓冲
// 采集模式说明：
// - Polling only: 使用独立高频线程主动调用 XInputGetState
//   XInput 没有与 GameInput 对等的 reading callback，因此不再提供 callback 模式。

class XInputDataProvider : public IDataProvider {
public:
    XInputDataProvider();
    ~XInputDataProvider() override;

    void SetActiveDevice(DWORD userIndex, const std::string& deviceName = "");
    void Update(DWORD userIndex, const std::string& deviceName = "");
    void StopPolling();
    void SetPollingInterval(uint32_t intervalUs);
    uint32_t GetPollingInterval() const;
    void SetAcquisitionMode(ProviderAcquisitionMode mode);
    ProviderAcquisitionMode GetAcquisitionMode() const;
    void Reset();

    // IDataProvider 接口
    std::string GetStateJSON() override;
    bool HasData() const override;
    // Auto 模式只消费扳机批次，保留 HID 摇杆与设备统计；序列化在锁外进行。
    bool PopulateTriggerDocument(rapidjson::Document& doc);
    std::string GetName() const override { return "XInput"; }

    // 延迟记录接口
    void SetLatencyRecording(bool recording) override;
    bool IsLatencyRecording() const override;
    void SetOnlyOnStickChange(bool enabled) override;
    bool GetOnlyOnStickChange() const override;
    void ClearLatencyHistory() override;
    void SetLatencyAlgorithm(LatencyAlgorithm algo) override;
    void SetStatsOnlyRawLatency(bool enabled);

private:
    class Poller final : public HighFrequencyPoller {
    public:
        explicit Poller(XInputDataProvider& owner)
            : m_owner(owner) {}

    protected:
        bool Poll() override;

    private:
        XInputDataProvider& m_owner;
    };

    static uint64_t GetTimestampUs();
    bool PollCurrentState();
    void EnsureAcquisitionActive();
    void StopAcquisition();
    std::string BuildStateJSON();

    mutable std::mutex m_mutex;
    Poller m_poller;
    DWORD m_userIndex = 0;
    std::string m_deviceName = "Xbox Controller (XInput)";
    bool m_hasTarget = false;
    bool m_hasData = false;
    bool m_connected = false;
    bool m_hasPacketNumber = false;
    DWORD m_lastPacketNumber = 0;
    uint64_t m_lastPacketTimestampUs = 0;

    float m_lx = 0.0f;
    float m_ly = 0.0f;
    float m_rx = 0.0f;
    float m_ry = 0.0f;
    float m_triggerL = 0.0f;
    float m_triggerR = 0.0f;
    uint8_t m_triggerLRaw = 0;
    uint8_t m_triggerRRaw = 0;
    uint32_t m_buttons = 0;

    float m_lastLX = 0.0f;
    float m_lastLY = 0.0f;
    float m_lastRX = 0.0f;
    float m_lastRY = 0.0f;

    std::deque<StickSample> m_leftBuffer;
    std::deque<StickSample> m_rightBuffer;

    // 逐报文扳机采样：按 dwPacketNumber 变化计入，一次状态更新 = 一个样本
    TriggerSampleRing m_triggerSamplesL;
    TriggerSampleRing m_triggerSamplesR;

    PollingStatsTracker m_samplingStats;
    PollingStatsTracker m_stats;
};
