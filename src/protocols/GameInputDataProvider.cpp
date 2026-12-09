#include "protocols/GameInputDataProvider.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "GameInputHelper.h"
#include "GamepadHID.h"
#include "Logger.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;
using namespace GameInput::v3;

namespace {

constexpr GameInputKind kProviderReadingKinds =
    static_cast<GameInputKind>(
        GameInputKindGamepad |
        GameInputKindControllerAxis |
        GameInputKindControllerButton |
        GameInputKindControllerSwitch);

uint64_t GetTimestampUs() {
    static LARGE_INTEGER freq = {};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(now.QuadPart * 1'000'000 / freq.QuadPart);
}

void ApplyNormalizedState(
    const GameInputHelper::NormalizedState& state,
    float& lx,
    float& ly,
    float& rx,
    float& ry,
    float& triggerL,
    float& triggerR,
    uint32_t& buttons) {
    lx = state.leftThumbstickX;
    ly = state.leftThumbstickY;
    rx = state.rightThumbstickX;
    ry = state.rightThumbstickY;
    triggerL = state.leftTrigger;
    triggerR = state.rightTrigger;
    buttons = state.buttons;
}

void ClearReadingIdentity(IGameInputReading*& reading) {
    if (reading) {
        reading->Release();
        reading = nullptr;
    }
}

void ReplaceReadingIdentity(IGameInputReading*& slot, IGameInputReading* reading) {
    if (slot == reading) {
        return;
    }

    if (reading) {
        reading->AddRef();
    }

    ClearReadingIdentity(slot);
    slot = reading;
}

} // namespace

GameInputPoller::~GameInputPoller() {
    Stop();
    std::lock_guard<std::mutex> lock(m_mutex);
    ClearLastReadingIdentityLocked();
}

void GameInputPoller::SetTarget(const GUID& containerId, const std::string& deviceName) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_containerId != containerId || m_deviceName != deviceName) {
        m_lx = m_ly = m_rx = m_ry = 0.0f;
        m_triggerL = m_triggerR = 0.0f;
        m_buttons = 0;
        m_lastLX = m_lastLY = m_lastRX = m_lastRY = 0.0f;
        ClearLastReadingIdentityLocked();
        m_leftBuffer.clear();
        m_rightBuffer.clear();
        m_triggerSamplesL.Clear();
        m_triggerSamplesR.Clear();
        m_stats.Reset();
    }
    m_containerId = containerId;
    m_deviceName = deviceName;
}

bool GameInputPoller::Poll() {
    GUID cid;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        cid = m_containerId;
    }

    if (cid == GUID_NULL) return false;

    IGameInputReading* reading = nullptr;
    if (!g_gameInputHelper.GetCurrentReading(cid, kProviderReadingKinds, &reading) || !reading) {
        return false;
    }

    GameInputHelper::NormalizedState state;
    if (!g_gameInputHelper.GetStateFromReading(cid, reading, state)) {
        reading->Release();
        return false;
    }

    uint64_t readingTimestampUs = reading->GetTimestamp();
    if (readingTimestampUs == 0) {
        readingTimestampUs = GetTimestampUs();
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    ApplyNormalizedState(state, m_lx, m_ly, m_rx, m_ry, m_triggerL, m_triggerR, m_buttons);

    const bool isNewReading = (m_lastReadingIdentity != reading);
    if (!isNewReading) {
        reading->Release();
        return true;
    }

    ReplaceReadingIdentity(m_lastReadingIdentity, reading);

    // 一次新的 reading 就是一帧设备状态：按报文记录扳机值
    m_triggerSamplesL.Push(static_cast<uint8_t>(m_triggerL * 255.0f));
    m_triggerSamplesR.Push(static_cast<uint8_t>(m_triggerR * 255.0f));

    const size_t kMaxSamples = 128;

    m_leftBuffer.push_back({ m_lx, m_ly, readingTimestampUs });
    if (m_leftBuffer.size() > kMaxSamples) m_leftBuffer.pop_front();

    m_rightBuffer.push_back({ m_rx, m_ry, readingTimestampUs });
    if (m_rightBuffer.size() > kMaxSamples) m_rightBuffer.pop_front();

    const bool stickChanged = (m_lx != m_lastLX || m_ly != m_lastLY ||
                               m_rx != m_lastRX || m_ry != m_lastRY);

    m_stats.RecordTimestamp(readingTimestampUs);
    const double intervalMs = m_stats.GetCachedLatency();
    m_stats.RecordLatencySample(readingTimestampUs, intervalMs, stickChanged);

    m_lastLX = m_lx;
    m_lastLY = m_ly;
    m_lastRX = m_rx;
    m_lastRY = m_ry;
    reading->Release();
    return true;
}

void GameInputPoller::ResetState() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_lx = m_ly = m_rx = m_ry = 0.0f;
    m_triggerL = m_triggerR = 0.0f;
    m_buttons = 0;
    m_lastLX = m_lastLY = m_lastRX = m_lastRY = 0.0f;
    ClearLastReadingIdentityLocked();
    m_leftBuffer.clear();
    m_rightBuffer.clear();
    m_triggerSamplesL.Clear();
    m_triggerSamplesR.Clear();
    m_stats.Reset();
}

void GameInputPoller::ClearLastReadingIdentityLocked() {
    ClearReadingIdentity(m_lastReadingIdentity);
}

void GameInputPoller::ExtractTriggerBatches(TriggerSampleBatch& left, TriggerSampleBatch& right) {
    std::lock_guard<std::mutex> lock(m_mutex);
    left = ExtractTriggerBatch(m_triggerSamplesL);
    right = ExtractTriggerBatch(m_triggerSamplesR);
}

void GameInputPoller::GetLatestState(float& lx, float& ly, float& rx, float& ry,
                                     float& triggerL, float& triggerR, uint32_t& buttons,
                                     std::deque<StickSample>& leftBuffer, std::deque<StickSample>& rightBuffer,
                                     double& reportRate, double& jitter, double& latency) {
    std::lock_guard<std::mutex> lock(m_mutex);
    lx = m_lx;
    ly = m_ly;
    rx = m_rx;
    ry = m_ry;
    triggerL = m_triggerL;
    triggerR = m_triggerR;
    buttons = m_buttons;

    leftBuffer = std::move(m_leftBuffer);
    rightBuffer = std::move(m_rightBuffer);
    m_leftBuffer.clear();
    m_rightBuffer.clear();

    reportRate = m_stats.GetCachedReportRate();
    jitter = m_stats.GetCachedJitter();
    latency = m_stats.GetCachedLatency();
}

GameInputDataProvider::GameInputDataProvider() = default;

GameInputDataProvider::~GameInputDataProvider() {
    StopPolling();
    std::lock_guard<std::mutex> lock(m_mutex);
    ClearLastReadingIdentityLocked();
}

void GameInputDataProvider::SetAcquisitionMode(ProviderAcquisitionMode mode) {
    if (mode == m_acquisitionMode) return;

    StopPolling();
    m_acquisitionMode = mode;

    LogToFrontend(std::string("[GameInput] Acquisition mode set to: ") +
                  (mode == ProviderAcquisitionMode::Callback ? "Callback" : "Polling"), "info");

    if (m_containerId != GUID_NULL) {
        SetActiveDevice(m_containerId, m_deviceName);
    }
}

ProviderAcquisitionMode GameInputDataProvider::GetAcquisitionMode() const {
    return m_acquisitionMode;
}

void GameInputDataProvider::SetActiveDevice(const GUID& containerId, const std::string& deviceName) {
    const bool targetChanged = (m_containerId != containerId);
    const uint64_t runtimeGeneration = g_gameInputHelper.GetRuntimeGeneration();
    const bool runtimeChanged = m_gameInputRuntimeGeneration != runtimeGeneration;
    if (runtimeChanged) {
        // 先跨过旧回调的注销屏障，再按新运行库代次重新注册。
        StopCallback();
        m_gameInputRuntimeGeneration = runtimeGeneration;
    }
    m_deviceName = deviceName.empty() ? "GameInput Gamepad" : deviceName;
    if (targetChanged) {
        Reset();
        LogToFrontend("[GameInput][Binding] Data provider target changed: device=\"" + m_deviceName +
                      "\", mode=" +
                      (m_acquisitionMode == ProviderAcquisitionMode::Polling ? "polling" : "callback") + ".",
                      "info");
    }

    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        m_poller.SetTarget(containerId, m_deviceName);
        if (!m_poller.IsRunning()) {
            m_poller.Start(m_poller.GetInterval());
        }
    } else if (m_containerId != containerId || m_readingToken == 0 || runtimeChanged) {
        if (!runtimeChanged) {
            StopCallback();
        }
        m_containerId = containerId;
        StartCallback();
    }

    m_containerId = containerId;
    m_hasData = true;
}

void GameInputDataProvider::StopPolling() {
    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        m_poller.Stop();
    } else {
        StopCallback();
    }
}

void GameInputDataProvider::StartCallback() {
    if (m_readingToken != 0 || m_containerId == GUID_NULL) return;

    bool temporarilyUnavailable = false;
    const bool ok = g_gameInputHelper.RegisterReadingCallback(
        m_containerId,
        kProviderReadingKinds,
        OnReadingCallback,
        this,
        &m_readingToken,
        m_gameInputRuntimeGeneration,
        &temporarilyUnavailable);

    if (!ok) {
        // 重建或等待设备重连是暂时不可用，保留用户的 Callback 选择，下次刷新重试。
        if (temporarilyUnavailable) return;
        LogToFrontend("[GameInput] Failed to start callback mode, falling back to polling", "warn");
        m_acquisitionMode = ProviderAcquisitionMode::Polling;
        m_poller.SetTarget(m_containerId, m_deviceName);
        m_poller.Start(m_poller.GetInterval());
    } else {
        LogToFrontend("[GameInput][Handshake] Reading callback active: device=\"" + m_deviceName +
                      "\", token=" + std::to_string(static_cast<unsigned long long>(m_readingToken)) + ".",
                      "debug");
    }
}

void GameInputDataProvider::StopCallback() {
    if (m_readingToken != 0) {
        g_gameInputHelper.UnregisterReadingCallback(m_readingToken, m_gameInputRuntimeGeneration);
        m_readingToken = 0;
    }
}

void CALLBACK GameInputDataProvider::OnReadingCallback(
    _In_ GameInputCallbackToken /*callbackToken*/,
    _In_ void* context,
    _In_ IGameInputReading* reading) {
    auto* self = static_cast<GameInputDataProvider*>(context);
    self->ProcessReading(reading);
}

void GameInputDataProvider::ProcessReading(IGameInputReading* reading) {
    GUID containerId = GUID_NULL;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        containerId = m_containerId;
    }

    if (containerId == GUID_NULL || !reading) return;

    ConsumeReading(reading);

    IGameInputReading* ownedReference = nullptr;
    IGameInputReading* reference = reading;
    while (true) {
        IGameInputReading* next = nullptr;
        if (!g_gameInputHelper.GetNextReading(containerId, kProviderReadingKinds, reference, &next) || !next) {
            break;
        }
        if (ownedReference) {
            ownedReference->Release();
        }
        ConsumeReading(next);
        ownedReference = next;
        reference = next;
    }

    if (ownedReference) {
        ownedReference->Release();
    }
}

void GameInputDataProvider::ConsumeReading(IGameInputReading* reading) {
    if (!reading) return;

    GUID containerId = GUID_NULL;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        containerId = m_containerId;
    }

    if (containerId == GUID_NULL) return;

    GameInputHelper::NormalizedState state;
    if (!g_gameInputHelper.GetStateFromReading(containerId, reading, state)) {
        return;
    }

    uint64_t ts = reading->GetTimestamp();
    if (ts == 0) {
        ts = GetTimestampUs();
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    ApplyNormalizedState(state, m_lx, m_ly, m_rx, m_ry, m_triggerL, m_triggerR, m_buttons);

    const bool isNewReading = (m_lastReadingIdentity != reading);
    if (!isNewReading) {
        m_hasData = true;
        return;
    }

    ReplaceReadingIdentity(m_lastReadingIdentity, reading);

    // Callback 模式：回调消费到的每个 reading 都是一帧设备状态
    m_triggerSamplesL.Push(static_cast<uint8_t>(m_triggerL * 255.0f));
    m_triggerSamplesR.Push(static_cast<uint8_t>(m_triggerR * 255.0f));

    const size_t kMaxSamples = 128;
    m_leftBuffer.push_back({ m_lx, m_ly, ts });
    if (m_leftBuffer.size() > kMaxSamples) m_leftBuffer.pop_front();

    m_rightBuffer.push_back({ m_rx, m_ry, ts });
    if (m_rightBuffer.size() > kMaxSamples) m_rightBuffer.pop_front();

    const bool stickChanged = (m_lx != m_lastLX || m_ly != m_lastLY ||
                               m_rx != m_lastRX || m_ry != m_lastRY);

    m_callbackStats.RecordTimestamp(ts);
    const double intervalMs = m_callbackStats.GetCachedLatency();
    m_callbackStats.RecordLatencySample(ts, intervalMs, stickChanged);

    m_lastLX = m_lx;
    m_lastLY = m_ly;
    m_lastRX = m_rx;
    m_lastRY = m_ry;
    m_hasData = true;
}

void GameInputDataProvider::SetPollingInterval(uint32_t intervalUs) {
    m_poller.SetInterval(intervalUs);
}

uint32_t GameInputDataProvider::GetPollingInterval() const {
    return m_poller.GetInterval();
}

bool GameInputDataProvider::HasData() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_hasData;
}

void GameInputDataProvider::Reset() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_hasData = false;
    m_leftBuffer.clear();
    m_rightBuffer.clear();
    m_triggerSamplesL.Clear();
    m_triggerSamplesR.Clear();
    m_lx = m_ly = m_rx = m_ry = 0;
    m_triggerL = m_triggerR = 0;
    m_buttons = 0;
    m_lastLX = m_lastLY = m_lastRX = m_lastRY = 0.0f;
    ClearLastReadingIdentityLocked();
    m_poller.ResetState();
    m_callbackStats.Reset();
}

void GameInputDataProvider::ClearLastReadingIdentityLocked() {
    ClearReadingIdentity(m_lastReadingIdentity);
}

void GameInputDataProvider::SetLatencyRecording(bool recording) {
    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        m_poller.SetLatencyRecording(recording);
    } else {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_callbackStats.SetLatencyRecording(recording);
    }
}

bool GameInputDataProvider::IsLatencyRecording() const {
    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        return m_poller.IsLatencyRecording();
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    return m_callbackStats.IsLatencyRecording();
}

void GameInputDataProvider::SetOnlyOnStickChange(bool enabled) {
    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        m_poller.SetOnlyOnStickChange(enabled);
    } else {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_callbackStats.SetOnlyOnStickChange(enabled);
    }
}

bool GameInputDataProvider::GetOnlyOnStickChange() const {
    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        return m_poller.GetOnlyOnStickChange();
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    return m_callbackStats.GetOnlyOnStickChange();
}

void GameInputDataProvider::ClearLatencyHistory() {
    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        m_poller.ClearLatencySamples();
    } else {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_callbackStats.ClearLatencySamples();
    }
}

void GameInputDataProvider::SetLatencyAlgorithm(LatencyAlgorithm algo) {
    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        m_poller.SetLatencyAlgorithm(algo);
    } else {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_callbackStats.SetLatencyAlgorithm(algo);
    }
}

std::string GameInputDataProvider::GetStateJSON() {
    double reportRate = 0.0;
    double jitter = 0.0;
    double latency = 0.0;
    TriggerSampleBatch triggerBatchL, triggerBatchR;

    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        std::deque<StickSample> leftBuf;
        std::deque<StickSample> rightBuf;

        m_poller.GetLatestState(m_lx, m_ly, m_rx, m_ry, m_triggerL, m_triggerR, m_buttons,
                                leftBuf, rightBuf, reportRate, jitter, latency);
        m_poller.ExtractTriggerBatches(triggerBatchL, triggerBatchR);

        std::lock_guard<std::mutex> lock(m_mutex);
        m_leftBuffer.insert(m_leftBuffer.end(), leftBuf.begin(), leftBuf.end());
        m_rightBuffer.insert(m_rightBuffer.end(), rightBuf.begin(), rightBuf.end());

        const size_t kMaxSamples = 128;
        while (m_leftBuffer.size() > kMaxSamples) m_leftBuffer.pop_front();
        while (m_rightBuffer.size() > kMaxSamples) m_rightBuffer.pop_front();
    } else {
        reportRate = m_callbackStats.GetCachedReportRate();
        jitter = m_callbackStats.GetCachedJitter();
        latency = m_callbackStats.GetCachedLatency();
    }

    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_acquisitionMode != ProviderAcquisitionMode::Polling) {
        // Callback 模式：批次由回调线程写入 provider 自己的环形缓冲
        triggerBatchL = ExtractTriggerBatch(m_triggerSamplesL);
        triggerBatchR = ExtractTriggerBatch(m_triggerSamplesR);
    }

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "gamepad_data", a);
    d.AddMember("deviceName", Value(m_deviceName.c_str(), a), a);
    d.AddMember("protocol", "GameInput", a);
    d.AddMember("dataSource", "gameinput", a);
    d.AddMember("buttons", static_cast<uint64_t>(m_buttons), a);

    Value ls(kArrayType);
    for (const auto& s : m_leftBuffer) {
        Value pt(kObjectType);
        pt.AddMember("x", s.x, a);
        pt.AddMember("y", s.y, a);
        pt.AddMember("t", static_cast<uint64_t>(s.timestamp), a);
        ls.PushBack(pt, a);
    }
    d.AddMember("leftStick", ls, a);

    Value rs(kArrayType);
    for (const auto& s : m_rightBuffer) {
        Value pt(kObjectType);
        pt.AddMember("x", s.x, a);
        pt.AddMember("y", s.y, a);
        pt.AddMember("t", static_cast<uint64_t>(s.timestamp), a);
        rs.PushBack(pt, a);
    }
    d.AddMember("rightStick", rs, a);

    d.AddMember("triggerL", static_cast<int>(m_triggerL * 255.0f), a);
    d.AddMember("triggerR", static_cast<int>(m_triggerR * 255.0f), a);
    AddTriggerBatchMember(d, "triggerBatchL", triggerBatchL, a);
    AddTriggerBatchMember(d, "triggerBatchR", triggerBatchR, a);
    AddTriggerBatchDroppedMember(d, triggerBatchL.dropped + triggerBatchR.dropped, a);
    d.AddMember("reportRate", reportRate, a);
    d.AddMember("jitter", jitter, a);
    d.AddMember("latency", latency, a);
    d.AddMember("acquisitionMode", Value(ProviderAcquisitionModeToString(m_acquisitionMode), a), a);

    std::deque<LatencySample> latencySamples =
        (m_acquisitionMode == ProviderAcquisitionMode::Polling)
            ? m_poller.ExtractLatencySamples()
            : m_callbackStats.ExtractLatencySamples();

    if (!latencySamples.empty()) {
        Value latencyObj(kObjectType);
        Value tArr(kArrayType);
        Value vArr(kArrayType);
        for (const auto& sample : latencySamples) {
            tArr.PushBack(static_cast<uint64_t>(sample.timestamp), a);
            vArr.PushBack(sample.intervalMs, a);
        }
        latencyObj.AddMember("t", tArr, a);
        latencyObj.AddMember("v", vArr, a);
        d.AddMember("newLatencySamples", latencyObj, a);
    }

    const bool recording = (m_acquisitionMode == ProviderAcquisitionMode::Polling)
        ? m_poller.IsLatencyRecording()
        : m_callbackStats.IsLatencyRecording();
    const bool onlyOnStickChange = (m_acquisitionMode == ProviderAcquisitionMode::Polling)
        ? m_poller.GetOnlyOnStickChange()
        : m_callbackStats.GetOnlyOnStickChange();

    d.AddMember("latencyOnlyOnStickChange", onlyOnStickChange, a);
    d.AddMember("latencyRecording", recording, a);

    m_leftBuffer.clear();
    m_rightBuffer.clear();

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

void GameInputDataProvider::SetStatsOnlyMode(bool enabled) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_statsOnlyMode = enabled;
}

bool GameInputDataProvider::IsStatsOnlyMode() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_statsOnlyMode;
}

void GameInputDataProvider::SetStatsOnlyRawLatency(bool enabled) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_statsOnlyRawLatency = enabled;
    m_poller.SetStatsOnlyRawLatency(enabled);
    m_callbackStats.SetStatsOnlyRawLatency(enabled);
}

std::string GameInputDataProvider::GetStatsOnlyJSON() {
    double reportRate = 0.0;
    double jitter = 0.0;
    double latency = 0.0;
    std::deque<LatencySample> latencySamples;

    if (m_acquisitionMode == ProviderAcquisitionMode::Polling) {
        std::deque<StickSample> leftBuf;
        std::deque<StickSample> rightBuf;
        m_poller.GetLatestState(m_lx, m_ly, m_rx, m_ry, m_triggerL, m_triggerR, m_buttons,
                                leftBuf, rightBuf, reportRate, jitter, latency);
        latencySamples = m_poller.ExtractLatencySamples();
    } else {
        std::lock_guard<std::mutex> lock(m_mutex);
        reportRate = m_callbackStats.GetCachedReportRate();
        jitter = m_callbackStats.GetCachedJitter();
        latency = m_callbackStats.GetCachedLatency();
        latencySamples = m_callbackStats.ExtractLatencySamples();
    }

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "gamepad_data", a);
    d.AddMember("statsOnlyMode", true, a);
    d.AddMember("connected", true, a);
    d.AddMember("deviceName", Value(m_deviceName.c_str(), a), a);
    d.AddMember("protocol", "GameInput", a);
    d.AddMember("dataSource", "gameinput", a);
    d.AddMember("reportRate", reportRate, a);
    d.AddMember("jitter", jitter, a);
    d.AddMember("latency", latency, a);
    d.AddMember("gameInputActive", true, a);

    if (!latencySamples.empty()) {
        Value samplesObj(kObjectType);
        Value tArr(kArrayType);
        Value vArr(kArrayType);
        for (const auto& sample : latencySamples) {
            tArr.PushBack(static_cast<uint64_t>(sample.timestamp), a);
            vArr.PushBack(sample.intervalMs, a);
        }
        samplesObj.AddMember("t", tArr, a);
        samplesObj.AddMember("v", vArr, a);
        d.AddMember("newLatencySamples", samplesObj, a);
    }

    const bool recording = (m_acquisitionMode == ProviderAcquisitionMode::Polling)
        ? m_poller.IsLatencyRecording()
        : m_callbackStats.IsLatencyRecording();
    const bool onlyOnStickChange = (m_acquisitionMode == ProviderAcquisitionMode::Polling)
        ? m_poller.GetOnlyOnStickChange()
        : m_callbackStats.GetOnlyOnStickChange();
    const bool rawLatency = (m_acquisitionMode == ProviderAcquisitionMode::Polling)
        ? m_poller.GetStatsOnlyRawLatency()
        : m_callbackStats.GetStatsOnlyRawLatency();

    d.AddMember("latencyRecording", recording, a);
    d.AddMember("latencyOnlyOnStickChange", onlyOnStickChange, a);
    d.AddMember("statsOnlyRawLatency", rawLatency, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}
