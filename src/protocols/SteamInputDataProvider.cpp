#ifdef CM_STEAM_BUILD
#include "protocols/SteamInputDataProvider.h"
#include "Logger.h"
#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"

using namespace rapidjson;

SteamInputDataProvider::~SteamInputDataProvider() {
    StopPolling();
}

void SteamInputDataProvider::Reset() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_poller) {
        m_poller->ResetState();
    }
    m_hasData = false;
}

void SteamInputDataProvider::EnsurePollerCreated() {
    if (m_poller) return;

    auto snapshot = SteamService().GetActionHandleSnapshot();
    auto locker = []() { return SteamService().LockMutex(); };
    m_poller = std::make_unique<SteamInputPoller>(std::move(locker), snapshot);
}

void SteamInputDataProvider::SetActiveDevice(uint64_t steamHandle) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_activeHandle != steamHandle) {
        if (m_poller) {
            m_poller->ResetState();
        }
        m_activeHandle = steamHandle;
        m_hasData = false;
    }

    if (!steamHandle) return;

    EnsurePollerCreated();

    m_poller->SetTargetHandle(steamHandle);
    if (!m_poller->IsRunning()) {
        SteamService().StartHighFrequencyPolling();
        m_poller->Start(m_pollingIntervalUs);
        LogToFrontend("[SteamInput] High-frequency polling started (" +
                      std::to_string(m_pollingIntervalUs) + "us)", "info");
    }
    m_hasData = true;
}

void SteamInputDataProvider::StopPolling() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_poller && m_poller->IsRunning()) {
        m_poller->Stop();
        SteamService().StopHighFrequencyPolling();
        LogToFrontend("[SteamInput] High-frequency polling stopped", "info");
    }
}

void SteamInputDataProvider::SetPollingInterval(uint32_t intervalUs) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_pollingIntervalUs = intervalUs;
    if (m_poller && m_poller->IsRunning()) {
        m_poller->SetInterval(intervalUs);
    }
}

uint32_t SteamInputDataProvider::GetPollingInterval() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_pollingIntervalUs;
}

SteamMotionData SteamInputDataProvider::GetLatestMotionData() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_poller) return {};

    float lx, ly, rx, ry, triggerL, triggerR;
    uint32_t buttons;
    std::deque<StickSample> leftBuf, rightBuf;
    double reportRate, jitter, latency;
    SteamMotionData motion;

    m_poller->GetLatestState(lx, ly, rx, ry, triggerL, triggerR, buttons,
                             leftBuf, rightBuf, reportRate, jitter, latency, motion);
    return motion;
}

// ── 延迟记录接口 ──────────────────────────────────────────────

void SteamInputDataProvider::SetLatencyRecording(bool recording) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_poller) m_poller->SetLatencyRecording(recording);
}

bool SteamInputDataProvider::IsLatencyRecording() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_poller ? m_poller->IsLatencyRecording() : false;
}

void SteamInputDataProvider::SetOnlyOnStickChange(bool enabled) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_poller) m_poller->SetOnlyOnStickChange(enabled);
}

bool SteamInputDataProvider::GetOnlyOnStickChange() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_poller ? m_poller->GetOnlyOnStickChange() : false;
}

void SteamInputDataProvider::ClearLatencyHistory() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_poller) m_poller->ClearLatencySamples();
}

void SteamInputDataProvider::SetLatencyAlgorithm(LatencyAlgorithm algo) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_poller) m_poller->SetLatencyAlgorithm(algo);
}

bool SteamInputDataProvider::HasData() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_hasData;
}

std::string SteamInputDataProvider::GetStateJSON() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_poller) return "{}";

    float lx, ly, rx, ry, triggerL, triggerR;
    uint32_t buttons;
    std::deque<StickSample> leftBuffer, rightBuffer;
    double reportRate, jitter, latency;
    SteamMotionData motion;
    TriggerSampleBatch triggerBatchL, triggerBatchR;

    m_poller->GetLatestState(lx, ly, rx, ry, triggerL, triggerR, buttons,
                             leftBuffer, rightBuffer, reportRate, jitter, latency, motion);
    m_poller->ExtractTriggerBatches(triggerBatchL, triggerBatchR);

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "gamepad_data", a);
    d.AddMember("connected", true, a);
    d.AddMember("steamInputDataMode", true, a);
    d.AddMember("dataSource", "steaminput", a);
    d.AddMember("protocol", "SteamInput", a);
    d.AddMember("steamInputActive", true, a);
    if (m_activeHandle != 0) {
        const std::string steamHandle = std::to_string(m_activeHandle);
        d.AddMember("steamHandle", Value(steamHandle.c_str(), a), a);
    }

    d.AddMember("axesMode", "absolute", a);
    d.AddMember("reportRate", reportRate, a);
    double lat = reportRate > 0 ? (1000.0 / reportRate) : 0.0;
    d.AddMember("latency", lat, a);
    d.AddMember("jitter", jitter, a);

    // 延迟样本（增量同步）
    auto pendingSnap = m_poller->ExtractLatencySamples();
    if (!pendingSnap.empty()) {
        Value latencyObj(kObjectType);
        Value tArr(kArrayType);
        Value vArr(kArrayType);
        for (const auto& ls : pendingSnap) {
            tArr.PushBack((uint64_t)ls.timestamp, a);
            vArr.PushBack(ls.intervalMs, a);
        }
        latencyObj.AddMember("t", tArr, a);
        latencyObj.AddMember("v", vArr, a);
        d.AddMember("newLatencySamples", latencyObj, a);
    }

    d.AddMember("latencyOnlyOnStickChange", m_poller->GetOnlyOnStickChange(), a);
    d.AddMember("latencyRecording", m_poller->IsLatencyRecording(), a);

    // Buttons and triggers
    d.AddMember("buttons", buttons, a);
    d.AddMember("triggerL", static_cast<int>(triggerL * 255.0f), a);
    d.AddMember("triggerR", static_cast<int>(triggerR * 255.0f), a);
    AddTriggerBatchMember(d, "triggerBatchL", triggerBatchL, a);
    AddTriggerBatchMember(d, "triggerBatchR", triggerBatchR, a);
    AddTriggerBatchDroppedMember(d, triggerBatchL.dropped + triggerBatchR.dropped, a);

    // Pack stick buffers
    Value leftArr(kArrayType);
    for (const auto& pt : leftBuffer) {
        Value p(kObjectType);
        p.AddMember("x", pt.x, a);
        p.AddMember("y", -pt.y, a); // Y axis inverted for canvas
        p.AddMember("t", (uint64_t)pt.timestamp, a);
        leftArr.PushBack(p, a);
    }
    d.AddMember("leftStick", leftArr, a);

    Value rightArr(kArrayType);
    for (const auto& pt : rightBuffer) {
        Value p(kObjectType);
        p.AddMember("x", pt.x, a);
        p.AddMember("y", -pt.y, a); // Y axis inverted for canvas
        p.AddMember("t", (uint64_t)pt.timestamp, a);
        rightArr.PushBack(p, a);
    }
    d.AddMember("rightStick", rightArr, a);

    // Current axes
    Value currentAxes(kArrayType);
    currentAxes.PushBack(lx, a);
    currentAxes.PushBack(ly, a);
    currentAxes.PushBack(rx, a);
    currentAxes.PushBack(ry, a);
    d.AddMember("axes", currentAxes, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}
#endif // CM_STEAM_BUILD
