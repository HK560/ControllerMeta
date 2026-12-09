#include "DataPipeline.h"
#include "GamepadManager.h"
#include "GamepadHID.h"
#include "GamepadXInput.h"
#include "DeviceDatabase.h"
#include "HidMonitorService.h"
#include "OverlayServer.h"
#include "AppHost.h"
#include "SettingsManager.h"
#include "ISteamService.h"
#include "GameInputHelper.h"
#include "protocols/GameInputDataProvider.h"
#include "protocols/XInputDataProvider.h"
#include "AdaptiveTrigger.h"
#include "Logger.h"
#include "BuildInfo.h"
#include "InputDiagnostics.h"
#include "tools/ToolWindowManager.h"

#ifdef CM_STEAM_BUILD
#include "protocols/SteamInputDataProvider.h"
#endif

#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"
#include <algorithm>
#include <cmath>
#include <chrono>

using namespace rapidjson;

namespace {

constexpr uint64_t kRumbleKeepAliveIntervalMs = 16;
constexpr uint64_t kRumbleDiagnosticsIntervalMs = 5000;

void UpsertBoolMember(Document& doc, const char* name, bool value) {
    auto& alloc = doc.GetAllocator();
    if (doc.HasMember(name)) {
        doc[name].SetBool(value);
        return;
    }

    Value key(name, alloc);
    doc.AddMember(key.Move(), value, alloc);
}

void UpsertIntMember(Document& doc, const char* name, int value) {
    auto& alloc = doc.GetAllocator();
    if (doc.HasMember(name)) {
        doc[name].SetInt(value);
        return;
    }

    Value key(name, alloc);
    doc.AddMember(key.Move(), value, alloc);
}

uint64_t SteadyNowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(
        steady_clock::now().time_since_epoch()).count());
}

bool ShouldLogWithInterval(uint64_t& lastMs, uint64_t intervalMs) {
    const uint64_t now = SteadyNowMs();
    if (now - lastMs < intervalMs) {
        return false;
    }
    lastMs = now;
    return true;
}

std::string BuildSteamInputNoActionPayload(const IGamepad& device) {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "gamepad_data", a);
    d.AddMember("connected", true, a);
    d.AddMember("dataSource", "steaminput", a);
    d.AddMember("steamInputNoActionData", true, a);
    // 没有真实输入时的占位包：前端不得把它当成一次扳机采样
    d.AddMember("inputPending", true, a);
    d.AddMember("deviceName", Value(device.GetName().c_str(), a), a);
    d.AddMember("reportRate", 0.0, a);
    d.AddMember("latency", 0.0, a);
    d.AddMember("jitter", 0.0, a);
    d.AddMember("buttons", 0, a);
    d.AddMember("triggerL", 0, a);
    d.AddMember("triggerR", 0, a);

    Value leftArr(kArrayType);
    Value rightArr(kArrayType);
    d.AddMember("leftStick", leftArr, a);
    d.AddMember("rightStick", rightArr, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

std::string BuildExplicitSourcePendingPayload(const IGamepad& device, DataSource source, const char* protocolName) {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "gamepad_data", a);
    d.AddMember("connected", true, a);
    d.AddMember("dataSource", Value(DataSourceToString(source), a), a);
    // 数据源尚未产出首帧时的占位包：前端不得把它当成一次扳机采样
    d.AddMember("inputPending", true, a);
    d.AddMember("deviceName", Value(device.GetName().c_str(), a), a);
    d.AddMember("protocol", Value(protocolName, a), a);
    d.AddMember("reportRate", 0.0, a);
    d.AddMember("latency", 0.0, a);
    d.AddMember("jitter", 0.0, a);
    d.AddMember("buttons", 0, a);
    d.AddMember("triggerL", 0, a);
    d.AddMember("triggerR", 0, a);

    Value leftArr(kArrayType);
    Value rightArr(kArrayType);
    d.AddMember("leftStick", leftArr, a);
    d.AddMember("rightStick", rightArr, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

bool TryResolveIndependentTriggers(IGamepad& device, float& outLT, float& outRT) {
    outLT = 0.0f;
    outRT = 0.0f;

    const GUID containerId = device.GetContainerId();
    if (containerId != GUID_NULL && g_gameInputHelper.GetTriggers(containerId, outLT, outRT)) {
        return true;
    }

    const int xinputIndex = device.GetResolvedXInputIndex();
    if (xinputIndex < 0 || !GamepadXInput::InitializeAPI()) {
        return false;
    }

    XINPUT_STATE_T state = {};
    if (GamepadXInput::GetState(static_cast<DWORD>(xinputIndex), &state) != ERROR_SUCCESS) {
        return false;
    }

    outLT = state.Gamepad.bLeftTrigger / 255.0f;
    outRT = state.Gamepad.bRightTrigger / 255.0f;
    return true;
}

SteamControllerInfo ResolveSteamInputHandle(const IGamepad& device) {
    const uint64_t handle = device.GetSteamInputHandle();
    if (handle != 0) {
        SteamControllerInfo byHandle = SteamService().FindByHandle(handle);
        if (byHandle.IsValid()) {
            return byHandle;
        }
    }

    return SteamControllerInfo{};
}

DataSource ResolveEffectiveDataSource(const IGamepad& device, bool allowCrossProtocolAssists) {
    if (allowCrossProtocolAssists) {
        return device.GetDataSource();
    }

    switch (device.GetProtocol()) {
        case GamepadProtocol::XInput:
            return DataSource::XInput;
        case GamepadProtocol::GameInput:
            return DataSource::GameInput;
        case GamepadProtocol::SteamInput:
            return DataSource::SteamInput;
        case GamepadProtocol::HID:
        case GamepadProtocol::DirectInput:
        default:
            return DataSource::Auto;
    }
}

void UpdateHidTriggerOverrideState(IGamepad& device, bool active, float left, float right) {
    if (device.GetProtocol() != GamepadProtocol::HID) {
        return;
    }

    auto& hid = static_cast<GamepadHID&>(device);
    if (!active) {
        hid.OverrideTriggers(0, 0, false);
        return;
    }

    const auto toByte = [](float value) -> uint8_t {
        const long scaled = std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f);
        return static_cast<uint8_t>(scaled);
    };

    hid.OverrideTriggers(toByte(left), toByte(right), true);
}

} // namespace



DataPipeline& DataPipeline::Get() {
    static DataPipeline instance;
    return instance;
}

void DataPipeline::Initialize(GamepadManager* gm, OverlayServer* overlay) {
    m_gamepadManager = gm;
    m_overlayServer = overlay;
    const uint32_t sharedProviderIntervalUs = SettingsManager::Get().gameInputIntervalUs;
    m_xinputProvider = std::make_unique<XInputDataProvider>();
    m_xinputProvider->SetPollingInterval(sharedProviderIntervalUs);
    m_gameInputProvider = std::make_unique<GameInputDataProvider>();
    m_gameInputProvider->SetPollingInterval(sharedProviderIntervalUs);
#ifdef CM_STEAM_BUILD
    m_steamProvider = std::make_unique<SteamInputDataProvider>();
    m_steamProvider->SetPollingInterval(sharedProviderIntervalUs);
#endif
    
    // Apply saved latency algorithm to global HID stats
    GamepadHID::SetUseMedianCalculation(SettingsManager::Get().latencyAlgorithm == (int)LatencyAlgorithm::Decent);
}

// ─── Trigger Linkage ─────────────────────────────────────

void DataPipeline::PublishRumbleSession() {
    if (!AppHost::Get().IsFrontendReady()) return;
    Document doc;
    doc.SetObject();
    auto& alloc = doc.GetAllocator();
    doc.AddMember("type", "rumble_session", alloc);
    const auto session = std::to_string(m_rumbleSession);
    doc.AddMember("session", Value(session.c_str(), alloc), alloc);
    StringBuffer buffer;
    Writer<StringBuffer> writer(buffer);
    doc.Accept(writer);
    PostJson(buffer.GetString());
}

void DataPipeline::ResetRumbleOutput() {
    if (m_lastVibLeft != 0 || m_lastVibRight != 0 || m_lastVibTriggerL != 0 || m_lastVibTriggerR != 0) {
        // 使用保存的连接代次停止旧端点，不能重新解析成刚插入的新设备。
        if (m_rumbleGameInputGeneration != 0) {
            g_gameInputHelper.SetRumble(m_rumbleContainerId, 0, 0, 0, 0, m_rumbleGameInputGeneration);
        }
        if (m_rumbleSteamHandle != 0 && SteamService().FindByHandle(m_rumbleSteamHandle).IsValid()) {
            SteamService().SetVibration(m_rumbleSteamHandle, 0, 0, 0, 0);
        }
        const auto previous = m_rumbleDevice.lock();
        const bool sameConnection = m_rumbleGameInputGeneration == 0 ||
            g_gameInputHelper.GetRumbleGeneration(m_rumbleContainerId) == m_rumbleGameInputGeneration;
        if (m_rumbleUsedDirect && sameConnection && previous && m_gamepadManager->IsDevicePresent(previous.get()) &&
            previous->GetProtocol() != GamepadProtocol::GameInput &&
            previous->GetResolvedXInputIndex() == m_rumbleXInputIndex) {
            previous->SetVibration(0, 0);
        }
    }
    m_lastVibLeft = m_lastVibRight = m_lastVibTriggerL = m_lastVibTriggerR = 0;
    m_lastVibTime = 0;
    m_triggerLinkage = false;
    m_rumbleWarningLogged = false;
    m_rumbleUsedDirect = false;
}

void DataPipeline::SyncRumbleTarget(const std::shared_ptr<IGamepad>& active) {
    GUID containerId = active ? active->GetContainerId() : GUID_NULL;
    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    // XInput 配对歧义不影响真实容器身份；用户主动分离协议时只允许原生 GameInput。
    const bool allowGameInput = active && (active->GetProtocol() == GamepadProtocol::GameInput ||
        m_gamepadManager->IsUnifiedDeviceRecognitionEnabled());
    const uint64_t generation = allowGameInput ? g_gameInputHelper.GetRumbleGeneration(containerId) : 0;
    uint64_t steamHandle = 0;
    if (active) {
        const auto source = ResolveEffectiveDataSource(*active, allowCrossProtocolAssists);
        if (source == DataSource::SteamInput || (allowCrossProtocolAssists && m_steamInputDataMode)) {
            steamHandle = ResolveSteamInputHandle(*active).handle;
        }
    }
    const int xinputIndex = active ? active->GetResolvedXInputIndex() : -1;
    if (m_rumbleTargetConnected == static_cast<bool>(active) &&
        m_rumbleDevice.lock() == active && m_rumbleGameInputGeneration == generation &&
        m_rumbleSteamHandle == steamHandle && m_rumbleXInputIndex == xinputIndex &&
        m_rumbleContainerId == containerId) return;

    ResetRumbleOutput();
    m_rumbleDevice = active;
    m_rumbleTargetConnected = static_cast<bool>(active);
    m_rumbleContainerId = containerId;
    m_rumbleGameInputGeneration = generation;
    m_rumbleSteamHandle = steamHandle;
    m_rumbleXInputIndex = xinputIndex;
    ++m_rumbleSession;
    PublishRumbleSession();
}

bool DataPipeline::IsRumbleSessionCurrent(const std::string& session) {
    auto active = m_gamepadManager->GetActiveDevice();
    SyncRumbleTarget(active);
    const bool current = active && session == std::to_string(m_rumbleSession);
    if (!current) {
        ++m_rejectedRumbleSessionCount;
        const uint64_t now = GetTickCount64();
        if (m_rejectedRumbleSessionCount == 1 || now - m_lastRejectedRumbleLogMs >= kRumbleDiagnosticsIntervalMs) {
            char message[240];
            snprintf(message, sizeof(message),
                "[Vibration][SessionRejected] currentSession=%llu, active=%d, missingSession=%d, rejectedTotal=%llu",
                static_cast<unsigned long long>(m_rumbleSession), static_cast<bool>(active), session.empty(),
                static_cast<unsigned long long>(m_rejectedRumbleSessionCount));
            LogToFrontend(message, "warn");
            m_lastRejectedRumbleLogMs = now;
        }
    }
    return current;
}

void DataPipeline::RecordRumbleFailure(IGamepad* active, float left, float right, float triggerL, float triggerR) {
    // 可能从 WM_INPUT 进入；这里只复制固定大小字段，系统查询延迟至 UI 定时器。
    m_lastRumbleFailure.timestampMs = GetTickCount64();
    m_lastRumbleFailure.session = m_rumbleSession;
    m_lastRumbleFailure.expectedGeneration = m_rumbleGameInputGeneration;
    m_lastRumbleFailure.containerId = active->GetContainerId();
    m_lastRumbleFailure.vendorId = active->GetVendorId();
    m_lastRumbleFailure.productId = active->GetProductId();
    m_lastRumbleFailure.xinputIndex = active->GetResolvedXInputIndex();
    m_lastRumbleFailure.windowActive = AppHost::Get().IsWindowActive();
    m_lastRumbleFailure.unified = m_gamepadManager->IsUnifiedDeviceRecognitionEnabled();
    m_lastRumbleFailure.gameInputOutputAllowed =
        active->GetProtocol() == GamepadProtocol::GameInput || m_lastRumbleFailure.unified;
    m_lastRumbleFailure.assists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    m_lastRumbleFailure.source = ResolveEffectiveDataSource(*active, m_lastRumbleFailure.assists);
    m_lastRumbleFailure.left = left;
    m_lastRumbleFailure.right = right;
    m_lastRumbleFailure.triggerL = triggerL;
    m_lastRumbleFailure.triggerR = triggerR;
    ++m_rumbleFailureCount;
    m_rumbleDiagnosticsPending = true;
    m_rumbleDiagnosticFollowups = 2;
}

void DataPipeline::FlushRumbleDiagnostics() {
    if (!m_rumbleDiagnosticsPending && m_rumbleDiagnosticFollowups == 0) return;
    const uint64_t now = GetTickCount64();
    if (m_lastRumbleDiagnosticsMs != 0 && now - m_lastRumbleDiagnosticsMs < kRumbleDiagnosticsIntervalMs) return;
    // 首次快照后只追加两次观测；复用原有全局节流，不在采集路径查询服务。
    if (!m_rumbleDiagnosticsPending) --m_rumbleDiagnosticFollowups;
    m_rumbleDiagnosticsPending = false;
    m_lastRumbleDiagnosticsMs = now;
    if (!m_lastRumbleFailure.gameInputOutputAllowed) {
        // 使用故障发生时的策略，避免之后切换设置掩盖真正的阻断原因。
        LogToFrontend("[Vibration][Routing] reason=protocol_split: GameInput output and recovery are disabled "
            "for this protocol entry. Enable unified device recognition or select a native GameInput device.", "warn");
    }
    LogToFrontend("[Vibration][Diagnostics] " + GetRumbleDiagnosticsJSON(), "warn");
}

void DataPipeline::FlushGameInputRecovery() {
    const uint64_t now = GetTickCount64();
    if (now - m_lastGameInputRecoveryCheckMs < 100) return;
    m_lastGameInputRecoveryCheckMs = now;

    auto active = m_gamepadManager->GetActiveDevice();
    if (!active) return;

    const bool allowGameInputOutput = active->GetProtocol() == GamepadProtocol::GameInput ||
        m_gamepadManager->IsUnifiedDeviceRecognitionEnabled();
    if (!allowGameInputOutput) return;

    const auto source = ResolveEffectiveDataSource(
        *active, m_gamepadManager->AreCrossProtocolAssistsEnabled());
    if (source == DataSource::SteamInput ||
        (m_gamepadManager->AreCrossProtocolAssistsEnabled() && m_steamInputDataMode)) {
        return;
    }

    const GUID containerId = active->GetContainerId();
    if (containerId != GUID_NULL && g_gameInputHelper.GetRumbleGeneration(containerId) == 0) {
        // 已知 HID/XInput 身份仍存在，但 GameInput 首次异步枚举漏设备时，受控重建运行库。
        g_gameInputHelper.EnsureDeviceAvailable(containerId);
    }
}

std::string DataPipeline::GetRumbleDiagnosticsJSON() {
    Document doc(kObjectType);
    auto& allocator = doc.GetAllocator();
    const auto now = GetTickCount64();
    doc.AddMember("schemaVersion", 1, allocator);
    doc.AddMember("snapshotUptimeMs", now, allocator);
    doc.AddMember("appVersion", APP_VERSION_STR, allocator);
    doc.AddMember("buildCommit", BUILD_COMMIT_STR, allocator);
    doc.AddMember("buildVariant", BUILD_VARIANT_STR, allocator);
    doc.AddMember("buildTimestamp", BUILD_TIMESTAMP_STR, allocator);
    doc.AddMember("session", Value(std::to_string(m_rumbleSession).c_str(), allocator), allocator);
    doc.AddMember("gripEnabled", m_rumbleGripEnabled, allocator);
    doc.AddMember("triggerEnabled", m_rumbleTriggerEnabled, allocator);
    doc.AddMember("triggerLinkage", m_triggerLinkage, allocator);
    doc.AddMember("steamInputDataMode", m_steamInputDataMode, allocator);
    doc.AddMember("steamAvailable", SteamService().IsAvailable(), allocator);
    doc.AddMember("windowActive", AppHost::Get().IsWindowActive(), allocator);
    doc.AddMember("unifiedRecognition", m_gamepadManager->IsUnifiedDeviceRecognitionEnabled(), allocator);
    doc.AddMember("crossProtocolAssists", m_gamepadManager->AreCrossProtocolAssistsEnabled(), allocator);
    doc.AddMember("triggerFailureSessions", m_rumbleFailureCount, allocator);
    doc.AddMember("rejectedSessionCommands", m_rejectedRumbleSessionCount, allocator);
    auto addChannels = [&](Value& object, float left, float right, float lt, float rt) {
        object.AddMember("left", left, allocator);
        object.AddMember("right", right, allocator);
        object.AddMember("triggerLeft", lt, allocator);
        object.AddMember("triggerRight", rt, allocator);
    };
    Value channels(kObjectType);
    addChannels(channels, m_lastVibLeft, m_lastVibRight, m_lastVibTriggerL, m_lastVibTriggerR);
    doc.AddMember("cachedRequest", channels, allocator);
    auto guidString = [&](const GUID& guid) {
        wchar_t text[40] = {};
        char utf8[80] = {};
        StringFromGUID2(guid, text, 40);
        WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8), nullptr, nullptr);
        return Value(utf8, allocator);
    };
    const auto active = m_gamepadManager->GetActiveDevice();
    const GUID containerId = active ? active->GetContainerId() : GUID_NULL;
    Value target(kObjectType);
    target.AddMember("connected", static_cast<bool>(active), allocator);
    target.AddMember("gameInputOutputAllowed", active &&
        (active->GetProtocol() == GamepadProtocol::GameInput ||
         m_gamepadManager->IsUnifiedDeviceRecognitionEnabled()), allocator);
    target.AddMember("containerId", guidString(containerId), allocator);
    target.AddMember("expectedGameInputGeneration", Value(std::to_string(m_rumbleGameInputGeneration).c_str(), allocator), allocator);
    target.AddMember("boundSteamHandle", Value(std::to_string(m_rumbleSteamHandle).c_str(), allocator), allocator);
    if (active) {
        target.AddMember("name", Value(active->GetName().c_str(), allocator), allocator);
        target.AddMember("path", Value(active->GetDevicePath().c_str(), allocator), allocator);
        target.AddMember("protocol", Value(active->GetProtocolString().c_str(), allocator), allocator);
        target.AddMember("dataSource", Value(DataSourceToString(active->GetDataSource()), allocator), allocator);
        target.AddMember("effectiveDataSource", Value(DataSourceToString(ResolveEffectiveDataSource(
            *active, m_gamepadManager->AreCrossProtocolAssistsEnabled())), allocator), allocator);
        target.AddMember("resolvedXInputSlot", active->GetResolvedXInputIndex(), allocator);
    }
    doc.AddMember("currentTarget", target, allocator);
    if (m_rumbleFailureCount != 0) {
        const auto& event = m_lastRumbleFailure;
        Value failure(kObjectType);
        failure.AddMember("session", Value(std::to_string(event.session).c_str(), allocator), allocator);
        failure.AddMember("ageMs", now - event.timestampMs, allocator);
        failure.AddMember("containerId", guidString(event.containerId), allocator);
        failure.AddMember("vendorId", event.vendorId, allocator);
        failure.AddMember("productId", event.productId, allocator);
        failure.AddMember("expectedGameInputGeneration", Value(std::to_string(event.expectedGeneration).c_str(), allocator), allocator);
        failure.AddMember("resolvedXInputSlot", event.xinputIndex, allocator);
        failure.AddMember("windowActive", event.windowActive, allocator);
        failure.AddMember("unifiedRecognition", event.unified, allocator);
        failure.AddMember("gameInputOutputAllowed", event.gameInputOutputAllowed, allocator);
        failure.AddMember("crossProtocolAssists", event.assists, allocator);
        failure.AddMember("effectiveDataSource", Value(DataSourceToString(event.source), allocator), allocator);
        addChannels(failure, event.left, event.right, event.triggerL, event.triggerR);
        doc.AddMember("lastTriggerFailure", failure, allocator);
    }
    Document gameInput;
    gameInput.Parse(g_gameInputHelper.GetDiagnosticsJSON(containerId).c_str());
    doc.AddMember("gameInput", Value(gameInput, allocator), allocator);
    doc.AddMember("environment", CollectInputEnvironment(allocator), allocator);
    StringBuffer buffer;
    Writer<StringBuffer> writer(buffer);
    doc.Accept(writer);
    return buffer.GetString();
}

void DataPipeline::InternalSetVibration(IGamepad* active, float left, float right, float triggerL, float triggerR) {
    if (!active) return;
    GUID containerId = active->GetContainerId();
    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*active, allowCrossProtocolAssists);
    const float gripLeft = m_rumbleGripEnabled ? left : 0.0f;
    const float gripRight = m_rumbleGripEnabled ? right : 0.0f;
    const float filteredTriggerL = m_rumbleTriggerEnabled ? triggerL : 0.0f;
    const float filteredTriggerR = m_rumbleTriggerEnabled ? triggerR : 0.0f;

    // 0. SteamInput 路由（显式选择或全局模式开启时）
    if ((source == DataSource::SteamInput || (allowCrossProtocolAssists && m_steamInputDataMode)) && SteamService().IsAvailable()) {
        const auto se = ResolveSteamInputHandle(*active);
        if (se.IsValid()) {
            SteamService().SetVibration(
                se.handle,
                gripLeft,
                gripRight,
                filteredTriggerL,
                filteredTriggerR);
            return;
        }
    }

    bool gameInputSuccess = false;
    // 原生 GameInput 以及统一模式下的精确容器输出独立于 XInput 配对状态。
    const bool allowGameInputOutput = active->GetProtocol() == GamepadProtocol::GameInput ||
        m_gamepadManager->IsUnifiedDeviceRecognitionEnabled();
    if (allowGameInputOutput && containerId != GUID_NULL && m_rumbleGameInputGeneration != 0) {
        // 两次会话检查之间也可能发生回调断连，不能因此改走可能已复用的 XInput 槽位。
        if (g_gameInputHelper.GetRumbleGeneration(containerId) != m_rumbleGameInputGeneration) return;
        gameInputSuccess = g_gameInputHelper.SetRumble(
            containerId, gripLeft, gripRight, filteredTriggerL, filteredTriggerR, m_rumbleGameInputGeneration);
    }
    if (!gameInputSuccess && (filteredTriggerL > 0 || filteredTriggerR > 0) && !m_rumbleWarningLogged) {
        RecordRumbleFailure(active, gripLeft, gripRight, filteredTriggerL, filteredTriggerR);
        m_rumbleWarningLogged = true;
    }
    // 双参兼容接口会把握把重新镜像到扳机；原生设备必须保留上面的完整四通道。
    if (active->GetProtocol() == GamepadProtocol::GameInput) return;

    // 2. 协议相关震动输出路径：Sony/Nintendo 优先直接 HID 输出；其余设备仅在 GameInput 失败时回退
    if (active->GetProtocol() == GamepadProtocol::HID) {
        uint16_t vid = active->GetVendorId();
        bool isSonyOrNintendo = (vid == 0x054C || vid == 0x057E);

        if (isSonyOrNintendo || !gameInputSuccess) {
            m_rumbleUsedDirect = true;
            active->SetVibration(gripLeft, gripRight);
        }
    } else {
        if (!gameInputSuccess) {
            m_rumbleUsedDirect = true;
            active->SetVibration(gripLeft, gripRight);
        }
    }
}

void DataPipeline::SetRumbleChannels(bool gripEnabled, bool triggerEnabled) {
    m_rumbleGripEnabled = gripEnabled;
    m_rumbleTriggerEnabled = triggerEnabled;

    auto active = m_gamepadManager ? m_gamepadManager->GetActiveDevice() : nullptr;
    if (m_gamepadManager) SyncRumbleTarget(active);
    if (!active) return;

    InternalSetVibration(active.get(), m_lastVibLeft, m_lastVibRight, m_lastVibTriggerL, m_lastVibTriggerR);
}

void DataPipeline::StopAllVibration() {
    ResetRumbleOutput();
    ++m_rumbleSession;
    PublishRumbleSession();

    // 停止扩展数据源的高频采集线程（设备切换时）
    if (m_xinputProvider) {
        m_xinputProvider->StopPolling();
    }
    if (m_gameInputProvider) {
        m_gameInputProvider->StopPolling();
    }
#ifdef CM_STEAM_BUILD
    if (m_steamProvider) {
        m_steamProvider->StopPolling();
    }
#endif
}

void DataPipeline::SetGameInputPollingInterval(uint32_t intervalUs) {
    if (m_xinputProvider) {
        m_xinputProvider->SetPollingInterval(intervalUs);
    }
    if (m_gameInputProvider) {
        m_gameInputProvider->SetPollingInterval(intervalUs);
    }
#ifdef CM_STEAM_BUILD
    if (m_steamProvider) {
        m_steamProvider->SetPollingInterval(intervalUs);
    }
#endif
    SettingsManager::Get().gameInputIntervalUs = intervalUs;
    SettingsManager::Get().SaveToFile();
}

uint32_t DataPipeline::GetGameInputPollingInterval() const {
    return SettingsManager::Get().gameInputIntervalUs;
}

void DataPipeline::SetGameInputAcquisitionMode(ProviderAcquisitionMode mode) {
    if (m_gameInputProvider) {
        m_gameInputProvider->SetAcquisitionMode(mode);
    }
}

ProviderAcquisitionMode DataPipeline::GetGameInputAcquisitionMode() const {
    if (m_gameInputProvider) {
        return m_gameInputProvider->GetAcquisitionMode();
    }
    return ProviderAcquisitionMode::Callback;
}

void DataPipeline::SetGameInputStatsOnlyMode(bool enabled) {
    if (m_gameInputProvider) {
        m_gameInputProvider->SetStatsOnlyMode(enabled);
    }
}

void DataPipeline::SetGameInputStatsOnlyRawLatency(bool enabled) {
    if (m_gameInputProvider) {
        m_gameInputProvider->SetStatsOnlyRawLatency(enabled);
    }
}

void DataPipeline::SetActiveSourceRawLatency(bool enabled) {
    auto device = m_gamepadManager ? m_gamepadManager->GetActiveDevice() : nullptr;
    if (!device) return;

    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*device, allowCrossProtocolAssists);

    switch (source) {
        case DataSource::XInput:
            if (m_xinputProvider) {
                m_xinputProvider->SetStatsOnlyRawLatency(enabled);
            }
            break;
        case DataSource::GameInput:
            if (m_gameInputProvider) {
                m_gameInputProvider->SetStatsOnlyRawLatency(enabled);
            }
            break;
        case DataSource::Auto:
            m_gamepadManager->SetStatsOnlyRawLatency(enabled);
            break;
        case DataSource::SteamInput:
        default:
            break;
    }
}

void DataPipeline::SetLatencyRecording(bool recording) {
    auto device = m_gamepadManager->GetActiveDevice();
    if (!device) return;

    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*device, allowCrossProtocolAssists);
    if (source == DataSource::XInput && m_xinputProvider) {
        m_xinputProvider->SetLatencyRecording(recording);
    }
    else if (source == DataSource::GameInput && m_gameInputProvider) {
        m_gameInputProvider->SetLatencyRecording(recording);
    }
#ifdef CM_STEAM_BUILD
    else if (source == DataSource::SteamInput && m_steamProvider) {
        m_steamProvider->SetLatencyRecording(recording);
    }
#endif
    else if (device->GetProtocol() == GamepadProtocol::HID) {
        static_cast<GamepadHID*>(device.get())->SetLatencyRecording(recording);
    }
}

void DataPipeline::SetLatencyOnlyOnStickChange(bool enabled) {
    auto device = m_gamepadManager->GetActiveDevice();
    if (!device) return;

    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*device, allowCrossProtocolAssists);
    if (source == DataSource::XInput && m_xinputProvider) {
        m_xinputProvider->SetOnlyOnStickChange(enabled);
    }
    else if (source == DataSource::GameInput && m_gameInputProvider) {
        m_gameInputProvider->SetOnlyOnStickChange(enabled);
    }
#ifdef CM_STEAM_BUILD
    else if (source == DataSource::SteamInput && m_steamProvider) {
        m_steamProvider->SetOnlyOnStickChange(enabled);
    }
#endif
    else if (device->GetProtocol() == GamepadProtocol::HID) {
        // 同时更新 GamepadManager 的全局状态，确保视图切换时保留设置
        m_gamepadManager->SetOnlyOnStickChange(enabled);
    }
}

void DataPipeline::ClearLatencyHistory() {
    auto device = m_gamepadManager->GetActiveDevice();
    if (!device) return;

    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*device, allowCrossProtocolAssists);
    if (source == DataSource::XInput && m_xinputProvider) {
        m_xinputProvider->ClearLatencyHistory();
    }
    else if (source == DataSource::GameInput && m_gameInputProvider) {
        m_gameInputProvider->ClearLatencyHistory();
    }
#ifdef CM_STEAM_BUILD
    else if (source == DataSource::SteamInput && m_steamProvider) {
        m_steamProvider->ClearLatencyHistory();
    }
#endif
    else if (device->GetProtocol() == GamepadProtocol::HID) {
        static_cast<GamepadHID*>(device.get())->ClearLatencyHistory();
    }
}

void DataPipeline::SetLatencyAlgorithm(LatencyAlgorithm algo) {
    auto device = m_gamepadManager->GetActiveDevice();
    if (!device) return;

    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*device, allowCrossProtocolAssists);
    if (source == DataSource::XInput && m_xinputProvider) {
        m_xinputProvider->SetLatencyAlgorithm(algo);
    }
    else if (source == DataSource::GameInput && m_gameInputProvider) {
        m_gameInputProvider->SetLatencyAlgorithm(algo);
    }
#ifdef CM_STEAM_BUILD
    else if (source == DataSource::SteamInput && m_steamProvider) {
        m_steamProvider->SetLatencyAlgorithm(algo);
    }
#endif
    else if (device->GetProtocol() == GamepadProtocol::HID) {
        static_cast<GamepadHID*>(device.get())->SetLatencyAlgorithm(algo);
    }
}

void DataPipeline::UpdateTriggerLinkageState(float left, float right) {
    UpdateManualRumble(left, right, left, right);
}

// 独立四通道手动回放：主电机与扳机可各自指定。
// 用于 EZVG 震动文件回放，扳机通道仅在支持 impulse trigger 的设备上生效。
void DataPipeline::UpdateManualRumble(float left, float right, float triggerL, float triggerR) {
    auto active = m_gamepadManager->GetActiveDevice();
    const uint64_t session = m_rumbleSession;
    SyncRumbleTarget(active);
    // 解析命令后若设备已被后台切换，本次强度属于旧会话，不能在这里重新绑定后发送。
    if (!active || session != m_rumbleSession) return;
    uint64_t now = GetTickCount64();
    const bool changed = (left != m_lastVibLeft || right != m_lastVibRight ||
                          triggerL != m_lastVibTriggerL || triggerR != m_lastVibTriggerR);

    if (changed || (now - m_lastVibTime >= kRumbleKeepAliveIntervalMs)) {
        InternalSetVibration(active.get(), left, right, triggerL, triggerR);
        m_lastVibLeft = left;
        m_lastVibRight = right;
        m_lastVibTriggerL = triggerL;
        m_lastVibTriggerR = triggerR;
        m_lastVibTime = now;
    }
}

void DataPipeline::TickManualRumbleKeepAlive(const std::shared_ptr<IGamepad>& active, uint64_t nowMs) {
    // 高频 Flush 只做轻量对象比较；端点代次最多按现有 16ms 节奏检查。
    if (m_rumbleDevice.lock() != active || nowMs - m_lastRumbleTargetCheck >= kRumbleKeepAliveIntervalMs) {
        SyncRumbleTarget(active);
        m_lastRumbleTargetCheck = nowMs;
    }
    if (!active || m_triggerLinkage) return;
    if (m_lastVibLeft == 0.0f && m_lastVibRight == 0.0f &&
        m_lastVibTriggerL == 0.0f && m_lastVibTriggerR == 0.0f) return;
    if (nowMs - m_lastVibTime < kRumbleKeepAliveIntervalMs) return;

    InternalSetVibration(active.get(), m_lastVibLeft, m_lastVibRight, m_lastVibTriggerL, m_lastVibTriggerR);
    m_lastVibTime = nowMs;
}

void DataPipeline::SetLightBar(uint8_t r, uint8_t g, uint8_t b) {
    auto active = m_gamepadManager->GetActiveDevice();
    if (!active) return;

#ifdef CM_STEAM_BUILD
    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*active, allowCrossProtocolAssists);
    if ((source == DataSource::SteamInput || (allowCrossProtocolAssists && m_steamInputDataMode)) && SteamService().IsAvailable()) {
        const auto se = ResolveSteamInputHandle(*active);
        if (se.IsValid()) {
            SteamService().SetLEDColor(se.handle, r, g, b);
            return;
        }
    }
#endif

    active->SetLightBar(r, g, b);
}

void DataPipeline::SetPlayerLED(uint8_t mask) {
    auto active = m_gamepadManager->GetActiveDevice();
    if (!active) return;

    // Steam Input 无接受掩码的 SetPlayerLED 接口，统一走原生 HID
    active->SetPlayerLED(mask);
}

void DataPipeline::SetAdaptiveTrigger(bool isRight, const AdaptiveTriggerEffect& effect) {
    auto active = m_gamepadManager->GetActiveDevice();
    if (!active) return;
    active->SetAdaptiveTrigger(isRight, effect);
}

void DataPipeline::FlushGamepadData() {
    if (!m_gamepadManager || !m_overlayServer) return;

    const uint64_t nowMs = GetTickCount64();
    m_overlayServer->SendHeartbeatIfNeeded(nowMs);

    std::string json;
    {
        auto device = m_gamepadManager->GetActiveDevice();
        TickManualRumbleKeepAlive(device, nowMs);
        if (!device) {
            // 断连态载荷需保留 type="gamepad_data" 以匹配前端断连与重置逻辑
            json = "{\"type\":\"gamepad_data\",\"connected\":false}";
        } else {

            // 按设备路由数据源
            const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
            DataSource source = ResolveEffectiveDataSource(*device, allowCrossProtocolAssists);
            float independentLT = 0.0f;
            float independentRT = 0.0f;
            bool hasIndependentTriggers = false;
            Document d;
            auto& a = d.GetAllocator();
            bool docPopulated = false;

            // Route 0: Stats-only mode — 极致轻量回报率检测，跳过所有数据处理
            // 提前判断并复用，避免后续 metadata guard 处重复向下转型
            bool isStatsOnly = false;
            if (source == DataSource::Auto && device->GetProtocol() == GamepadProtocol::HID) {
                auto* hidDevice = static_cast<GamepadHID*>(device.get());
                isStatsOnly = hidDevice->IsStatsOnlyMode() && hidDevice->IsDirectPollActive();
                if (isStatsOnly) {
                    json = hidDevice->GetStatsOnlyJSON();
                }
            }

            // Route 0.5: GameInput Stats-Only 模式
            if (json.empty() && source == DataSource::GameInput && m_gameInputProvider) {
                if (m_gameInputProvider->IsStatsOnlyMode()) {
                    GUID cid = device->GetContainerId();
                    if (cid != GUID_NULL) {
                        m_gameInputProvider->SetActiveDevice(cid, device->GetName());
                        if (m_gameInputProvider->HasData()) {
                            json = m_gameInputProvider->GetStatsOnlyJSON();
                            isStatsOnly = true;
                        }
                    }
                }
            }

            // Route 1: XInput（通过配对 XInput 槽位输出）
            if (json.empty() && source == DataSource::XInput && m_xinputProvider) {
                const int xinputIndex = device->GetResolvedXInputIndex();
                if (xinputIndex >= 0) {
                    m_xinputProvider->Update(static_cast<uint32_t>(xinputIndex), device->GetName());
                    if (m_xinputProvider->HasData()) {
                        json = m_xinputProvider->GetStateJSON();
                    }
                }

                if (json.empty()) {
                    json = BuildExplicitSourcePendingPayload(*device, source, "XInput");
                }
            }

            // Route 2: GameInput
            if (json.empty() && source == DataSource::GameInput && m_gameInputProvider) {
                GUID cid = device->GetContainerId();
                if (cid != GUID_NULL) {
                    m_gameInputProvider->SetActiveDevice(cid, device->GetName());
                    if (m_gameInputProvider->HasData()) {
                        json = m_gameInputProvider->GetStateJSON();
                    }
                }

                if (json.empty()) {
                    json = BuildExplicitSourcePendingPayload(*device, source, "GameInput");
                }
            }

#ifdef CM_STEAM_BUILD
            // Route 3: SteamInput（不回退到 HID/GameInput）
            if (json.empty() && (source == DataSource::SteamInput || (allowCrossProtocolAssists && m_steamInputDataMode))) {
                bool steamDataReady = false;
                if (SteamService().IsAvailable() && m_steamProvider) {
                    const auto sc = ResolveSteamInputHandle(*device);
                    if (sc.IsValid()) {
                        m_steamProvider->SetActiveDevice(sc.handle);
                        if (m_steamProvider->HasData()) {
                            json = m_steamProvider->GetStateJSON();
                            steamDataReady = true;
                        }
                    }
                }

                if (!steamDataReady) {
                    json = BuildSteamInputNoActionPayload(*device);

                    if (ShouldLogWithInterval(m_lastSteamActionToastMs, 5000)) {
                        AppHost::Get().ShowToast("toast.steaminput_action_unavailable", "error", 4000);
                    }
                }
            }
#endif

            // Route 4: Auto (default) — HID + 协议处理器 + GameInput/XInput 辅助
            if (json.empty() && source == DataSource::Auto && (!m_steamInputDataMode || !allowCrossProtocolAssists)) {
                // Auto 下启动已精确配对的 XInput 高频采集，而不是每次 UI 刷新只读取一个快照。
                const int xinputIndex = device->GetResolvedXInputIndex();
                if (allowCrossProtocolAssists && !device->HasProtocolHandler() &&
                    xinputIndex >= 0 && m_xinputProvider) {
                    m_xinputProvider->Update(static_cast<uint32_t>(xinputIndex), device->GetName());
                }
                hasIndependentTriggers =
                    allowCrossProtocolAssists &&
                    !device->HasProtocolHandler() &&
                    TryResolveIndependentTriggers(*device, independentLT, independentRT);
                UpdateHidTriggerOverrideState(*device, hasIndependentTriggers, independentLT, independentRT);

                // 核心性能路径：优先零拷贝原地填充 Document，避免二次序列化与反序列化
                if (device->PopulateStateDocument(d, a)) {
                    docPopulated = true;
                } else {
                    json = device->GetStateJSON();
                }
            }

            // Inject global app-level metadata
            if (!docPopulated && !json.empty()) {
                d.Parse(json.c_str());
            }

            if (docPopulated || (!d.HasParseError() && d.IsObject())) {
                const bool hidActive = (device->GetProtocol() == GamepadProtocol::HID);
                const bool xinputActive =
                    device->GetProtocol() == GamepadProtocol::XInput ||
                    (allowCrossProtocolAssists && device->SupportsXInput());
                const bool dinputActive = (device->GetProtocol() == GamepadProtocol::DirectInput);
                const bool isHardwareGameInputSupported =
                    device->GetProtocol() == GamepadProtocol::GameInput ||
                    (allowCrossProtocolAssists && (device->GetContainerId() != GUID_NULL));

                    UpsertBoolMember(d, "hidActive", hidActive);
                    UpsertBoolMember(d, "xinputActive", xinputActive);
                    UpsertBoolMember(d, "dinputActive", dinputActive);
                    UpsertBoolMember(d, "gameInputActive", isHardwareGameInputSupported);
                    const auto steamController = SteamService().IsAvailable()
                        ? ResolveSteamInputHandle(*device)
                        : SteamControllerInfo{};
                    UpsertBoolMember(d, "steamInputActive", steamController.IsValid());
                    if (steamController.IsValid()) {
                        const std::string steamHandle = std::to_string(steamController.handle);
                        if (d.HasMember("steamHandle")) {
                            d["steamHandle"].SetString(
                                steamHandle.c_str(),
                                static_cast<SizeType>(steamHandle.size()),
                                a);
                        } else {
                            d.AddMember("steamHandle", Value(steamHandle.c_str(), a), a);
                        }
                    }

                    if (!d.HasMember("deviceName")) {
                        d.AddMember("deviceName", Value(device->GetName().c_str(), a), a);
                    }

                    if (!d.HasMember("customName") && device) {
                        auto userEntry = DeviceDatabase::Instance().GetUserEntry(device->GetVendorId(), device->GetProductId());
                        if (userEntry.has_value() && !userEntry->name.empty()) {
                            d.AddMember("customName", Value(userEntry->name.c_str(), a), a);
                        }
                    }

                    if (!d.HasMember("layoutType")) {
                        std::string layout = "";
                        if (steamController.IsValid()) {
                            std::string lowerType = steamController.typeName;
                            std::transform(lowerType.begin(), lowerType.end(), lowerType.begin(), [](unsigned char c) { return (char)::tolower(c); });
                            if (lowerType.find("edge") != std::string::npos) {
                                layout = "dse";
                            } else if (lowerType.find("ps5") != std::string::npos || lowerType.find("dualsense") != std::string::npos) {
                                layout = "ds5";
                            } else if (lowerType.find("ps4") != std::string::npos || lowerType.find("dualshock") != std::string::npos) {
                                layout = "ds4";
                            } else if (lowerType.find("playstation") != std::string::npos || lowerType.find("ps") != std::string::npos) {
                                layout = "playstation";
                            } else if (lowerType.find("switch") != std::string::npos || lowerType.find("joy-con") != std::string::npos || lowerType.find("nintendo") != std::string::npos) {
                                layout = "nintendo";
                            } else {
                                layout = "xbox";
                            }
                        } else if (device->GetProtocol() == GamepadProtocol::XInput) {
                            layout = "xbox";
                        }
                        if (!layout.empty()) {
                            d.AddMember("layoutType", Value(layout.c_str(), a), a);
                        }
                    }

                if (!isStatsOnly) {
                    // 对普通 HID / Xbox 类设备，优先用 GameInput 获取独立 LT/RT；
                    // 若该链路不可用，则回退到已配对 XInput，避免重新退回 HID 合轴值。
                    if (hasIndependentTriggers) {
                        if (d.HasMember("triggerL")) d["triggerL"] = (int)std::lround(independentLT * 255.0f);
                        if (d.HasMember("triggerR")) d["triggerR"] = (int)std::lround(independentRT * 255.0f);
                        // Xbox 类设备的 HID 扳机常是合轴（LT/RT 互相抵消），此时以 XInput/GameInput
                        // 补强值作为唯一真值：HID 报文批次整批丢弃，避免分度记录与实时值互相矛盾。
                        // 前端据此按推送包记录补强值（与实时值同源），并显示"数据来自补强"的说明。
                        d.RemoveMember("triggerBatchL");
                        d.RemoveMember("triggerBatchR");
                        d.RemoveMember("triggerBatchDropped");
                        UpsertBoolMember(d, "triggerAssisted", true);
                    }

                    // 已配对 Xbox 的 Auto 扳机优先消费 XInput 采集批次，覆盖上面的兼容快照。
                    // 即使批次为空也保留字段，前端不能把同一最新值重复计为新样本。
                    if (source == DataSource::Auto && allowCrossProtocolAssists &&
                        !device->HasProtocolHandler() && device->GetResolvedXInputIndex() >= 0 &&
                        m_xinputProvider && m_xinputProvider->PopulateTriggerDocument(d)) {
                        hasIndependentTriggers = true;
                        independentLT = d["triggerL"].GetInt() / 255.0f;
                        independentRT = d["triggerR"].GetInt() / 255.0f;
                        UpsertBoolMember(d, "triggerAssisted", true);
                    }

                    if (m_triggerLinkage) {
                        float targetLT = 0.0f;
                        float targetRT = 0.0f;
                        if (hasIndependentTriggers) {
                            targetLT = independentLT;
                            targetRT = independentRT;
                        } else {
                            if (d.HasMember("triggerL") && d["triggerL"].IsInt()) targetLT = d["triggerL"].GetInt() / 255.0f;
                            if (d.HasMember("triggerR") && d["triggerR"].IsInt()) targetRT = d["triggerR"].GetInt() / 255.0f;
                        }
                        // 比例联动：左扳机控制左马达，右扳机控制右马达
                        UpdateTriggerLinkageState(targetLT, targetRT);
                    }

                    UpsertIntMember(d, "vibrationLeft",  (int)(m_lastVibLeft * 65535));
                    UpsertIntMember(d, "vibrationRight", (int)(m_lastVibRight * 65535));
                    UpsertBoolMember(d, "hasIMU", m_activeDeviceFeatures.motion);
                    UpsertBoolMember(d, "hasAdaptiveTriggers", device->HasAdaptiveTriggers());

                    if (steamController.IsValid()) {
                        d.AddMember("steamInputType", Value(steamController.typeName.c_str(), a), a);
                    }

                    if (!d.HasMember("dataSource")) {
                        d.AddMember("dataSource", Value(DataSourceToString(device->GetDataSource()), a), a);
                    }
                    if (!d.HasMember("protocol")) {
                        d.AddMember("protocol", Value(device->GetProtocolString().c_str(), a), a);
                    }
                }

                StringBuffer buf;
                Writer<StringBuffer> w(buf);
                d.Accept(w);
                json = buf.GetString();
            }
        }
    }

    if (json.empty()) {
        return;
    }

    m_overlayServer->BroadcastGamepadData(json);

    // 按需转发给显式订阅了高频输入流的独立工具窗口（零重复序列化；无订阅者时单次原子读取即跳过）
    ToolWindowManager::Get().BroadcastGamepadData(json);

    // 仅在主窗口激活或开启后台推送时投递到 WebView2
    auto& host = AppHost::Get();
    if (host.GetWebView() && (host.IsWindowActive() || SettingsManager::Get().backgroundPushEnabled)) {
        PostJson(json);
    }
}

void DataPipeline::FlushIMUData() {
    if (!m_gamepadManager) return;

    bool needMainWindow = m_imuStreamingEnabled && AppHost::Get().GetWebView();
    bool needOverlay = m_overlayServer && m_overlayServer->HasClients();

    if (!needMainWindow && !needOverlay) return;

    auto device = m_gamepadManager->GetActiveDevice();
    if (!device) return;

    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();
    DataSource source = ResolveEffectiveDataSource(*device, allowCrossProtocolAssists);

#ifdef CM_STEAM_BUILD
    if ((source == DataSource::SteamInput || (allowCrossProtocolAssists && m_steamInputDataMode)) && SteamService().IsAvailable() && m_steamProvider) {
        SteamMotionData motion = m_steamProvider->GetLatestMotionData();
        if (motion.valid) {
            Document d;
            d.SetObject();
            auto& a = d.GetAllocator();
            d.AddMember("type", "imu_state", a);

            Value q(kArrayType);
            q.PushBack(Value(motion.rotQuatX).Move(), a).PushBack(Value(motion.rotQuatY).Move(), a)
             .PushBack(Value(motion.rotQuatZ).Move(), a).PushBack(Value(motion.rotQuatW).Move(), a);
            d.AddMember("quaternion", q, a);

            Value accel(kArrayType);
            accel.PushBack(Value(motion.posAccelX).Move(), a).PushBack(Value(motion.posAccelY).Move(), a)
                 .PushBack(Value(motion.posAccelZ).Move(), a);
            d.AddMember("accelerometer", accel, a);

            Value gyro(kArrayType);
            gyro.PushBack(Value(motion.rotVelX).Move(), a).PushBack(Value(motion.rotVelY).Move(), a)
                .PushBack(Value(motion.rotVelZ).Move(), a);
            d.AddMember("gyroscope", gyro, a);

            StringBuffer buf;
            Writer<StringBuffer> w(buf);
            d.Accept(w);
            std::string json = buf.GetString();
            if (needMainWindow) {
                PostJson(json);
            }
            if (needOverlay) {
                m_overlayServer->BroadcastGamepadData(json);
            }
        }
        return;
    }
#endif

    if (source == DataSource::GameInput) {
        GameInput::v3::GameInputSensorsState motion;
        if (g_gameInputHelper.GetMotionState(device->GetContainerId(), motion)) {
            Document d;
            d.SetObject();
            auto& a = d.GetAllocator();
            d.AddMember("type", "imu_state", a);

            Value q(kArrayType);
            q.PushBack(Value(motion.orientationX).Move(), a).PushBack(Value(motion.orientationY).Move(), a)
             .PushBack(Value(motion.orientationZ).Move(), a).PushBack(Value(motion.orientationW).Move(), a);
            d.AddMember("quaternion", q, a);

            // GameInput 加速度单位为 G，角速度单位为 rad/s
            Value accel(kArrayType);
            accel.PushBack(Value(motion.accelerationInGX).Move(), a).PushBack(Value(motion.accelerationInGY).Move(), a)
                 .PushBack(Value(motion.accelerationInGZ).Move(), a);
            d.AddMember("accelerometer", accel, a);

            Value gyro(kArrayType);
            gyro.PushBack(Value(motion.angularVelocityInRadPerSecX).Move(), a).PushBack(Value(motion.angularVelocityInRadPerSecY).Move(), a)
                .PushBack(Value(motion.angularVelocityInRadPerSecZ).Move(), a);
            d.AddMember("gyroscope", gyro, a);

            StringBuffer buf;
            Writer<StringBuffer> w(buf);
            d.Accept(w);
            std::string json = buf.GetString();
            if (needMainWindow) {
                PostJson(json);
            }
            if (needOverlay) {
                m_overlayServer->BroadcastGamepadData(json);
            }
            return;
        }
    }

    if (device->HasIMU()) {
        std::string motionJson = device->GetIMUJSON();
        if (!motionJson.empty() && motionJson != "{}") {
            if (needMainWindow) {
                PostJson(motionJson);
            }
            if (needOverlay) {
                m_overlayServer->BroadcastGamepadData(motionJson);
            }
        }
    }
}

void DataPipeline::PushDeviceListToFrontend() {
    if (!m_gamepadManager || !AppHost::Get().IsFrontendReady() || !AppHost::Get().GetWebView()) return;

    auto devices = m_gamepadManager->GetAllDevices();
    std::string currentId = m_gamepadManager->GetSelectedDeviceId();
    const bool unifiedDeviceRecognitionEnabled = SettingsManager::Get().unifiedDeviceRecognitionEnabled;
    const bool unifiedRecognitionDegraded = m_gamepadManager->IsUnifiedDeviceRecognitionDegraded();
    const bool allowCrossProtocolAssists = m_gamepadManager->AreCrossProtocolAssistsEnabled();

    // 确保下发给前端的 selectedId 始终指向当前在线设备，防止热插拔后 UI 与后端活跃设备漂移
    bool selectedStillExists = false;
    for (const auto& dev : devices) {
        if (dev->GetDevicePath() == currentId) {
            selectedStillExists = true;
            break;
        }
    }

    if (devices.empty()) {
        currentId.clear();
        m_autoSelectDone = false;
    } else if (!selectedStillExists) {
        auto active = m_gamepadManager->GetActiveDevice();
        if (active) {
            currentId = active->GetDevicePath();
        }
        if (currentId.empty()) {
            currentId = devices[0]->GetDevicePath();
        }
        m_gamepadManager->SetSelectedDeviceId(currentId);
        m_autoSelectDone = true;
    } else {
        m_autoSelectDone = true;
    }
    SyncRumbleTarget(m_gamepadManager->GetActiveDevice());

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "device_list", a);
    d.AddMember("selectedId", Value(currentId.c_str(), a), a);
    const auto rumbleSession = std::to_string(m_rumbleSession);
    d.AddMember("rumbleSession", Value(rumbleSession.c_str(), a), a);
    d.AddMember("unifiedDeviceRecognitionEnabled", unifiedDeviceRecognitionEnabled, a);
    d.AddMember("unifiedRecognitionDegraded", unifiedRecognitionDegraded, a);
    d.AddMember("blockedDeviceCount", static_cast<uint64_t>(m_gamepadManager->GetBlockedDeviceCount()), a);
    uint64_t enabledFilterRuleCount = 0;
    for (const auto& rule : SettingsManager::Get().GetDeviceFilterRules()) {
        if (rule.enabled) ++enabledFilterRuleCount;
    }
    d.AddMember("enabledFilterRuleCount", enabledFilterRuleCount, a);

    Value arr(kArrayType);
    m_activeDeviceFeatures = DeviceFeatures{};
    for (const auto& dev : devices) {
        Value entry(kObjectType);
        entry.AddMember("name", Value(dev->GetName().c_str(), a), a);
        entry.AddMember("id", Value(dev->GetDevicePath().c_str(), a), a);
        entry.AddMember("connected", dev->IsConnected(), a);
        entry.AddMember("dataSourceLocked", !allowCrossProtocolAssists, a);
        entry.AddMember("protocol", Value(dev->GetProtocolString().c_str(), a), a);
        const std::string layoutType = dev->GetLayoutType();
        entry.AddMember("layoutType", Value(layoutType.c_str(), a), a);
        std::string protocolLabel = dev->GetProtocolString();
        if (dev->GetProtocol() == GamepadProtocol::XInput) {
            protocolLabel += " " + std::to_string(dev->GetPlayerIndex());
        }
        entry.AddMember("protocolLabel", Value(protocolLabel.c_str(), a), a);

        const DataSource dataSource = ResolveEffectiveDataSource(*dev, allowCrossProtocolAssists);
        entry.AddMember("dataSource", Value(DataSourceToString(dataSource), a), a);
        DeviceFeatureContext featureContext;
        featureContext.protocol = dev->GetProtocol();
        featureContext.source = dataSource;
        featureContext.nativeRumble = dev->HasNativeRumble();
        featureContext.nativeMotion = dev->HasIMU();
        featureContext.nativeAdaptiveTriggers = dev->HasAdaptiveTriggers();
        featureContext.xinputOutput = dev->GetProtocol() == GamepadProtocol::XInput ||
            (allowCrossProtocolAssists && dev->GetResolvedXInputIndex() >= 0);
        featureContext.gameInputOutput = dev->GetProtocol() == GamepadProtocol::GameInput || unifiedDeviceRecognitionEnabled;
        featureContext.xboxLayout = (layoutType == "xbox");
        if (featureContext.gameInputOutput) {
            featureContext.gameInputRuntimeUnsupported = g_gameInputHelper.IsRuntimeUnsupported();
            featureContext.gameInputEndpoint = g_gameInputHelper.GetRumbleCapabilities(dev->GetContainerId(), featureContext.gameInputMotors);
        }
        if (dataSource == DataSource::GameInput) {
            featureContext.gameInputMotion = g_gameInputHelper.HasMotion(dev->GetContainerId());
        }
        if ((dataSource == DataSource::SteamInput || (allowCrossProtocolAssists && m_steamInputDataMode)) && SteamService().IsAvailable()) {
            const auto steamController = ResolveSteamInputHandle(*dev);
            featureContext.steamOutput = steamController.IsValid();
            featureContext.steamMotion = steamController.hasMotion;
            featureContext.source = DataSource::SteamInput;
        }
        const auto features = ResolveDeviceFeatures(featureContext);
        if (dev->GetDevicePath() == currentId) m_activeDeviceFeatures = features;
        Value featureJson(kObjectType);
        const auto addSupport = [&](const char* name, const std::optional<bool>& support) {
            Value key(name, a);
            Value value;
            if (support.has_value()) value.SetBool(*support);
            featureJson.AddMember(key.Move(), value.Move(), a);
        };
        addSupport("gripRumble", features.gripRumble);
        addSupport("leftTriggerRumble", features.leftTriggerRumble);
        addSupport("rightTriggerRumble", features.rightTriggerRumble);
        featureJson.AddMember("adaptiveTriggers", features.adaptiveTriggers, a);
        featureJson.AddMember("motion", features.motion, a);
        featureJson.AddMember("gyroCalibration", features.gyroCalibration, a);
        featureJson.AddMember("statsOnly", features.statsOnly, a);
        featureJson.AddMember("rawLatency", features.rawLatency, a);
        featureJson.AddMember("rumbleReason", Value(features.rumbleReason, a), a);
        entry.AddMember("features", featureJson, a);
        const bool xinputSupported =
            dev->GetProtocol() == GamepadProtocol::XInput ||
            (allowCrossProtocolAssists && dev->SupportsXInput());
        entry.AddMember("xinputSupported", xinputSupported, a);
        const bool xinputPaired =
            allowCrossProtocolAssists &&
            dev->GetProtocol() == GamepadProtocol::HID &&
            dev->GetResolvedXInputIndex() >= 0;
        const bool xinputSelectable = allowCrossProtocolAssists && xinputPaired;
        entry.AddMember("xinputPaired", xinputPaired, a);
        entry.AddMember("xinputSelectable", xinputSelectable, a);
        const bool gameInputSupported =
            dev->GetProtocol() == GamepadProtocol::GameInput ||
            (allowCrossProtocolAssists && dev->GetContainerId() != GUID_NULL);
        entry.AddMember("gameInputSupported", gameInputSupported, a);

        if (SteamService().IsAvailable()) {
            const auto se = ResolveSteamInputHandle(*dev);
            if (se.IsValid()) {
                entry.AddMember("steamType", Value(se.typeName.c_str(), a), a);
                const std::string steamHandle = std::to_string(se.handle);
                entry.AddMember("steamHandle", Value(steamHandle.c_str(), a), a);
                entry.AddMember("steamInputSupported", true, a);
            }
        }
        arr.PushBack(entry, a);
    }
    d.AddMember("devices", arr, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    const std::string deviceListJson = buf.GetString();
    PostJson(deviceListJson);
    ToolWindowManager::Get().BroadcastDeviceList(deviceListJson);
    HidMonitorService::Get().NotifyDeviceContextChanged();
}

void DataPipeline::PostSteamStatus() {
    if (!AppHost::Get().GetWebView() || !AppHost::Get().IsFrontendReady()) return;

    bool available = SteamService().IsAvailable();
    auto controllers = SteamService().GetControllers();

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "steam_status", a);
    d.AddMember("available", available, a);
    d.AddMember("isSteamBuild", SteamService().IsSteamBuild(), a);
    d.AddMember("steamInputDataMode", m_steamInputDataMode, a);
    d.AddMember("steamInputActive", !controllers.empty(), a);
    d.AddMember("controllerCount", static_cast<int>(controllers.size()), a);

    Value arr(kArrayType);
    for (const auto& c : controllers) {
        Value cObj(kObjectType);
        cObj.AddMember("handle", c.handle, a);
        cObj.AddMember("type", Value(c.typeName.c_str(), a), a);
        arr.PushBack(cObj, a);
    }
    d.AddMember("controllers", arr, a);

    // Optional: read some global settings like gyro/haptics pref from Steam API if needed.

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);

    PostJson(buf.GetString());
}
