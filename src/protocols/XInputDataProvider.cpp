#include "protocols/XInputDataProvider.h"

#include <algorithm>

#include "Logger.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;

namespace {

constexpr size_t kMaxStickSamples = 128;

void AppendStickSample(std::deque<StickSample>& buffer,
                       float x,
                       float y,
                       uint64_t timestampUs,
                       int64_t rawX,
                       int64_t rawY) {
    buffer.push_back({ x, y, timestampUs, rawX, rawY });
    if (buffer.size() > kMaxStickSamples) {
        buffer.pop_front();
    }
}

} // namespace

uint64_t XInputDataProvider::GetTimestampUs() {
    static LARGE_INTEGER freq = {};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(now.QuadPart * 1'000'000 / freq.QuadPart);
}

bool XInputDataProvider::Poller::Poll() {
    return m_owner.PollCurrentState();
}

XInputDataProvider::XInputDataProvider()
    : m_poller(*this) {
    GamepadXInput::InitializeAPI();
}

XInputDataProvider::~XInputDataProvider() {
    StopAcquisition();
}

void XInputDataProvider::SetActiveDevice(DWORD userIndex, const std::string& deviceName) {
    const std::string resolvedName = deviceName.empty() ? "Xbox Controller (XInput)" : deviceName;

    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        changed = !m_hasTarget || m_userIndex != userIndex || m_deviceName != resolvedName;
        if (changed) {
            m_userIndex = userIndex;
            m_deviceName = resolvedName;
            m_hasTarget = true;
        }
    }

    if (changed) {
        Reset();
        LogToFrontend("[XInput][Binding] Data provider target changed: slot=" + std::to_string(userIndex) +
                      ", device=\"" + resolvedName + "\".", "info");
    }

    EnsureAcquisitionActive();
}

void XInputDataProvider::Update(DWORD userIndex, const std::string& deviceName) {
    SetActiveDevice(userIndex, deviceName);
}

void XInputDataProvider::StopPolling() {
    StopAcquisition();
}

void XInputDataProvider::SetPollingInterval(uint32_t intervalUs) {
    m_poller.SetInterval(intervalUs);
}

uint32_t XInputDataProvider::GetPollingInterval() const {
    return m_poller.GetInterval();
}

void XInputDataProvider::SetAcquisitionMode(ProviderAcquisitionMode mode) {
    (void)mode;
    EnsureAcquisitionActive();
}

ProviderAcquisitionMode XInputDataProvider::GetAcquisitionMode() const {
    return ProviderAcquisitionMode::Polling;
}

void XInputDataProvider::Reset() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_hasData = false;
    m_connected = false;
    m_hasPacketNumber = false;
    m_lastPacketNumber = 0;
    m_lastPacketTimestampUs = 0;

    m_lx = m_ly = m_rx = m_ry = 0.0f;
    m_triggerL = m_triggerR = 0.0f;
    m_triggerLRaw = m_triggerRRaw = 0;
    m_buttons = 0;

    m_lastLX = m_lastLY = m_lastRX = m_lastRY = 0.0f;
    m_leftBuffer.clear();
    m_rightBuffer.clear();
    m_triggerSamplesL.Clear();
    m_triggerSamplesR.Clear();
    m_samplingStats.Reset();
    m_stats.Reset();
}

void XInputDataProvider::SetLatencyRecording(bool recording) {
    m_stats.SetLatencyRecording(recording);
}

bool XInputDataProvider::IsLatencyRecording() const {
    return m_stats.IsLatencyRecording();
}

void XInputDataProvider::SetOnlyOnStickChange(bool enabled) {
    m_stats.SetOnlyOnStickChange(enabled);
}

bool XInputDataProvider::GetOnlyOnStickChange() const {
    return m_stats.GetOnlyOnStickChange();
}

void XInputDataProvider::ClearLatencyHistory() {
    m_stats.ClearLatencySamples();
}

void XInputDataProvider::SetLatencyAlgorithm(LatencyAlgorithm algo) {
    m_stats.SetLatencyAlgorithm(algo);
}

void XInputDataProvider::SetStatsOnlyRawLatency(bool enabled) {
    m_stats.SetStatsOnlyRawLatency(enabled);
    m_stats.ClearLatencySamples();
}

bool XInputDataProvider::HasData() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_hasTarget && m_hasData && m_connected;
}

void XInputDataProvider::EnsureAcquisitionActive() {
    bool shouldStart = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        shouldStart = m_hasTarget;
    }

    if (shouldStart && !m_poller.IsRunning()) {
        m_poller.Start(m_poller.GetInterval());
    }
}

void XInputDataProvider::StopAcquisition() {
    m_poller.Stop();
}

bool XInputDataProvider::PollCurrentState() {
    DWORD userIndex = 0;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_hasTarget) return false;
        userIndex = m_userIndex;
    }

    XINPUT_STATE_T state = {};
    if (GamepadXInput::GetState(userIndex, &state) != ERROR_SUCCESS) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_connected = false;
        m_hasData = false;
        m_hasPacketNumber = false;
        m_lastPacketNumber = 0;
        m_lastPacketTimestampUs = 0;
        m_lx = m_ly = m_rx = m_ry = 0.0f;
        m_triggerL = m_triggerR = 0.0f;
        m_triggerLRaw = m_triggerRRaw = 0;
        m_buttons = 0;
        m_lastLX = m_lastLY = m_lastRX = m_lastRY = 0.0f;
        m_leftBuffer.clear();
        m_rightBuffer.clear();
        m_triggerSamplesL.Clear();
        m_triggerSamplesR.Clear();
        m_samplingStats.Reset();
        m_stats.Reset();
        return false;
    }

    const GamepadXInput::NormalizedState normalized = GamepadXInput::NormalizeState(state);
    const uint64_t timestampUs = GetTimestampUs();

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_connected = true;
        m_hasData = true;
        m_samplingStats.RecordTimestamp(timestampUs);

        m_lx = normalized.lx;
        m_ly = normalized.ly;
        m_rx = normalized.rx;
        m_ry = normalized.ry;
        m_triggerL = static_cast<float>(normalized.triggerL) / 255.0f;
        m_triggerR = static_cast<float>(normalized.triggerR) / 255.0f;
        m_triggerLRaw = normalized.triggerL;
        m_triggerRRaw = normalized.triggerR;
        m_buttons = normalized.buttons;

        const bool packetChanged = !m_hasPacketNumber || state.dwPacketNumber != m_lastPacketNumber;
        if (!packetChanged) {
            return true;
        }

        // 一次 dwPacketNumber 变化就是一帧设备状态：按报文记录扳机值（含与前值相同的重复值）。
        m_triggerSamplesL.Push(m_triggerLRaw);
        m_triggerSamplesR.Push(m_triggerRRaw);

        const bool stickChanged = (m_lx != m_lastLX || m_ly != m_lastLY ||
                                   m_rx != m_lastRX || m_ry != m_lastRY);

        const double intervalMs = (m_lastPacketTimestampUs != 0 && timestampUs > m_lastPacketTimestampUs)
            ? static_cast<double>(timestampUs - m_lastPacketTimestampUs) / 1000.0
            : 0.0;

        m_stats.RecordTimestamp(timestampUs);
        m_stats.RecordLatencySample(timestampUs, intervalMs, stickChanged);

        AppendStickSample(m_leftBuffer, m_lx, m_ly, timestampUs, state.Gamepad.sThumbLX, state.Gamepad.sThumbLY);
        AppendStickSample(m_rightBuffer, m_rx, m_ry, timestampUs, state.Gamepad.sThumbRX, state.Gamepad.sThumbRY);

        m_lastLX = m_lx;
        m_lastLY = m_ly;
        m_lastRX = m_rx;
        m_lastRY = m_ry;
        m_hasPacketNumber = true;
        m_lastPacketNumber = state.dwPacketNumber;
        m_lastPacketTimestampUs = timestampUs;
    }
    return true;
}

std::string XInputDataProvider::BuildStateJSON() {
    DWORD userIndex = 0;
    std::string deviceName;
    uint8_t triggerL = 0;
    uint8_t triggerR = 0;
    uint32_t buttons = 0;
    double samplingRate = 0.0;
    double reportRate = 0.0;
    double jitter = 0.0;
    double latency = 0.0;
    bool latencyRecording = false;
    bool latencyOnlyOnStickChange = false;
    bool statsOnlyRawLatency = false;
    std::deque<StickSample> leftSamples;
    std::deque<StickSample> rightSamples;
    std::deque<LatencySample> latencySamples;
    TriggerSampleBatch triggerBatchL, triggerBatchR;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_hasTarget || !m_hasData) return "";

        userIndex = m_userIndex;
        deviceName = m_deviceName;
        triggerL = m_triggerLRaw;
        triggerR = m_triggerRRaw;
        buttons = m_buttons;
        samplingRate = m_samplingStats.GetCachedReportRate();
        reportRate = m_stats.GetCachedReportRate();
        jitter = m_stats.GetCachedJitter();
        latency = m_stats.GetCachedLatency();
        latencyRecording = m_stats.IsLatencyRecording();
        latencyOnlyOnStickChange = m_stats.GetOnlyOnStickChange();
        statsOnlyRawLatency = m_stats.GetStatsOnlyRawLatency();

        leftSamples.swap(m_leftBuffer);
        rightSamples.swap(m_rightBuffer);
        triggerBatchL = ExtractTriggerBatch(m_triggerSamplesL);
        triggerBatchR = ExtractTriggerBatch(m_triggerSamplesR);
        latencySamples = m_stats.ExtractLatencySamples();
    }

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "gamepad_data", a);
    d.AddMember("connected", true, a);
    d.AddMember("deviceName", Value(deviceName.c_str(), a), a);
    d.AddMember("protocol", "XInput", a);
    d.AddMember("dataSource", "xinput", a);
    d.AddMember("port", static_cast<int>(userIndex), a);
    d.AddMember("buttons", static_cast<uint64_t>(buttons), a);
    d.AddMember("samplingRate", samplingRate, a);
    d.AddMember("reportRate", reportRate, a);
    d.AddMember("jitter", jitter, a);
    d.AddMember("latency", latency, a);
    d.AddMember("acquisitionMode", Value(ProviderAcquisitionModeToString(GetAcquisitionMode()), a), a);
    d.AddMember("latencyOnlyOnStickChange", latencyOnlyOnStickChange, a);
    d.AddMember("latencyRecording", latencyRecording, a);
    d.AddMember("statsOnlyRawLatency", statsOnlyRawLatency, a);

    Value leftArr(kArrayType);
    for (const auto& sample : leftSamples) {
        Value point(kObjectType);
        point.AddMember("x", sample.x, a);
        point.AddMember("y", sample.y, a);
        point.AddMember("t", static_cast<uint64_t>(sample.timestamp), a);
        point.AddMember("rawX", static_cast<int>(sample.rawX), a);
        point.AddMember("rawY", static_cast<int>(sample.rawY), a);
        leftArr.PushBack(point, a);
    }
    d.AddMember("leftStick", leftArr, a);

    Value rightArr(kArrayType);
    for (const auto& sample : rightSamples) {
        Value point(kObjectType);
        point.AddMember("x", sample.x, a);
        point.AddMember("y", sample.y, a);
        point.AddMember("t", static_cast<uint64_t>(sample.timestamp), a);
        point.AddMember("rawX", static_cast<int>(sample.rawX), a);
        point.AddMember("rawY", static_cast<int>(sample.rawY), a);
        rightArr.PushBack(point, a);
    }
    d.AddMember("rightStick", rightArr, a);

    d.AddMember("triggerL", static_cast<int>(triggerL), a);
    d.AddMember("triggerR", static_cast<int>(triggerR), a);
    AddTriggerBatchMember(d, "triggerBatchL", triggerBatchL, a);
    AddTriggerBatchMember(d, "triggerBatchR", triggerBatchR, a);
    AddTriggerBatchDroppedMember(d, triggerBatchL.dropped + triggerBatchR.dropped, a);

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

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

bool XInputDataProvider::PopulateTriggerDocument(Document& doc) {
    TriggerSampleBatch left, right;
    uint8_t triggerL, triggerR;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_hasTarget || !m_hasData || !m_connected) return false;
        triggerL = m_triggerLRaw;
        triggerR = m_triggerRRaw;
        left = ExtractTriggerBatch(m_triggerSamplesL);
        right = ExtractTriggerBatch(m_triggerSamplesR);
    }

    auto& allocator = doc.GetAllocator();
    // HID 合轴值与其批次必须一起替换，不能混用两条采集路径。
    doc.RemoveMember("triggerL");
    doc.RemoveMember("triggerR");
    doc.RemoveMember("triggerBatchL");
    doc.RemoveMember("triggerBatchR");
    doc.RemoveMember("triggerBatchDropped");
    doc.AddMember("triggerL", static_cast<int>(triggerL), allocator);
    doc.AddMember("triggerR", static_cast<int>(triggerR), allocator);
    AddTriggerBatchMember(doc, "triggerBatchL", left, allocator);
    AddTriggerBatchMember(doc, "triggerBatchR", right, allocator);
    AddTriggerBatchDroppedMember(doc, left.dropped + right.dropped, allocator);
    return true;
}

std::string XInputDataProvider::GetStateJSON() {
    return BuildStateJSON();
}
