#ifdef CM_STEAM_BUILD
#include "protocols/SteamInputPoller.h"
#include "steam_api.h"

static uint64_t GetTimestampUs() {
    static LARGE_INTEGER freq = {};
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(now.QuadPart * 1'000'000 / freq.QuadPart);
}

SteamInputPoller::SteamInputPoller(MutexLocker locker, const SteamActionHandleSnapshot& handles)
    : m_locker(std::move(locker))
    , m_handles(handles) {
}

SteamInputPoller::~SteamInputPoller() {
    Stop();
}

void SteamInputPoller::SetTargetHandle(uint64_t handle) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_targetHandle != handle) {
        m_lx = m_ly = m_rx = m_ry = 0.0f;
        m_triggerL = m_triggerR = 0.0f;
        m_buttons = 0;
        m_lastLX = m_lastLY = m_lastRX = m_lastRY = 0.0f;
        m_lastButtons = 0;
        m_leftBuffer.clear();
        m_rightBuffer.clear();
        ClearTriggerSamplesLocked();
        m_stats.Reset();
    }
    m_targetHandle = handle;
}

void SteamInputPoller::ClearTarget() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_targetHandle = 0;
}

void SteamInputPoller::ResetState() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_lx = m_ly = m_rx = m_ry = 0.0f;
    m_triggerL = m_triggerR = 0.0f;
    m_buttons = 0;
    m_lastLX = m_lastLY = m_lastRX = m_lastRY = 0.0f;
    m_lastButtons = 0;
    m_leftBuffer.clear();
    m_rightBuffer.clear();
    ClearTriggerSamplesLocked();
    m_stats.Reset();
    m_latestMotion = {};
}

void SteamInputPoller::ClearTriggerSamplesLocked() {
    m_triggerSamplesL.Clear();
    m_triggerSamplesR.Clear();
    m_lastTriggerSampleL = 0;
    m_lastTriggerSampleR = 0;
    m_hasTriggerSample = false;
}

void SteamInputPoller::ExtractTriggerBatches(TriggerSampleBatch& left, TriggerSampleBatch& right) {
    std::lock_guard<std::mutex> lock(m_mutex);
    left = ExtractTriggerBatch(m_triggerSamplesL);
    right = ExtractTriggerBatch(m_triggerSamplesR);
}

void SteamInputPoller::GetLatestState(float& lx, float& ly, float& rx, float& ry,
                                       float& triggerL, float& triggerR, uint32_t& buttons,
                                       std::deque<StickSample>& leftBuffer,
                                       std::deque<StickSample>& rightBuffer,
                                       double& reportRate, double& jitter, double& latency,
                                       SteamMotionData& motion) {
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

    motion = m_latestMotion;
}

bool SteamInputPoller::Poll() {
    uint64_t handle;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        handle = m_targetHandle;
    }
    if (!handle) return false;

    // 获取 Steam 服务互斥量以安全调用 Steam API
    auto serviceLock = m_locker();
    if (!serviceLock.owns_lock()) return false;

    auto* si = SteamInput();
    if (!si) return false;

    si->RunFrame();

    // 确保使用正确的 action set
    auto actionSet = static_cast<InputActionSetHandle_t>(m_handles.actionSet);
    if (si->GetCurrentActionSet(static_cast<InputHandle_t>(handle)) != actionSet) {
        si->ActivateActionSet(static_cast<InputHandle_t>(handle), actionSet);
    }

    auto h = static_cast<InputHandle_t>(handle);

    // 读取模拟摇杆
    float lx = 0, ly = 0, rx = 0, ry = 0;
    float triggerL = 0, triggerR = 0;
    uint32_t buttons = 0;

    InputAnalogActionData_t move = si->GetAnalogActionData(h,
        static_cast<InputAnalogActionHandle_t>(m_handles.ahMove));
    if (move.bActive) { lx = move.x; ly = -move.y; }

    InputAnalogActionData_t camera = si->GetAnalogActionData(h,
        static_cast<InputAnalogActionHandle_t>(m_handles.ahCamera));
    if (camera.bActive) { rx = camera.x; ry = -camera.y; }

    InputAnalogActionData_t tl = si->GetAnalogActionData(h,
        static_cast<InputAnalogActionHandle_t>(m_handles.ahTriggerL));
    if (tl.bActive) { triggerL = tl.x; }

    InputAnalogActionData_t tr = si->GetAnalogActionData(h,
        static_cast<InputAnalogActionHandle_t>(m_handles.ahTriggerR));
    if (tr.bActive) { triggerR = tr.x; }

    // 读取数字按钮
    for (const auto& btn : m_handles.digitalBtns) {
        InputDigitalActionData_t d = si->GetDigitalActionData(h,
            static_cast<InputDigitalActionHandle_t>(btn.handle));
        if (d.bActive && d.bState) {
            buttons |= btn.mask;
        }
    }

    // 读取 IMU 数据
    InputMotionData_t imd = si->GetMotionData(h);
    SteamMotionData motion;
    motion.valid = true;
    motion.rotQuatX = imd.rotQuatX;
    motion.rotQuatY = imd.rotQuatY;
    motion.rotQuatZ = imd.rotQuatZ;
    motion.rotQuatW = imd.rotQuatW;
    motion.posAccelX = imd.posAccelX;
    motion.posAccelY = imd.posAccelY;
    motion.posAccelZ = imd.posAccelZ;
    motion.rotVelX = imd.rotVelX;
    motion.rotVelY = imd.rotVelY;
    motion.rotVelZ = imd.rotVelZ;

    serviceLock.unlock();

    uint64_t ts = GetTimestampUs();

    std::lock_guard<std::mutex> lock(m_mutex);
    m_lx = lx; m_ly = ly;
    m_rx = rx; m_ry = ry;
    m_triggerL = triggerL; m_triggerR = triggerR;
    m_buttons = buttons;
    m_latestMotion = motion;

    // 去重：仅在状态变化时记录时间戳和推入缓冲区
    const bool changed = (lx != m_lastLX || ly != m_lastLY ||
                          rx != m_lastRX || ry != m_lastRY ||
                          buttons != m_lastButtons);

    if (changed) {
        m_stats.RecordTimestamp(ts);

        constexpr size_t kMaxSamples = 5000;
        m_leftBuffer.push_back({lx, ly, ts});
        if (m_leftBuffer.size() > kMaxSamples) m_leftBuffer.pop_front();
        m_rightBuffer.push_back({rx, ry, ts});
        if (m_rightBuffer.size() > kMaxSamples) m_rightBuffer.pop_front();
    }

    // 延迟样本记录
    const double intervalMs = m_stats.GetCachedLatency();
    m_stats.RecordLatencySample(ts, intervalMs, changed);

    // 逐报文扳机采样：Steam Input 只提供轮询快照，没有报文序号，
    // 因此按"数值发生变化"计一个样本，避免同一状态被重复计数。
    const uint8_t triggerByteL = static_cast<uint8_t>(triggerL * 255.0f);
    const uint8_t triggerByteR = static_cast<uint8_t>(triggerR * 255.0f);
    if (!m_hasTriggerSample || triggerByteL != m_lastTriggerSampleL) {
        m_triggerSamplesL.Push(triggerByteL);
    }
    if (!m_hasTriggerSample || triggerByteR != m_lastTriggerSampleR) {
        m_triggerSamplesR.Push(triggerByteR);
    }
    m_hasTriggerSample = true;
    m_lastTriggerSampleL = triggerByteL;
    m_lastTriggerSampleR = triggerByteR;

    m_lastLX = lx; m_lastLY = ly;
    m_lastRX = rx; m_lastRY = ry;
    m_lastButtons = buttons;

    return true;
}
#endif // CM_STEAM_BUILD
