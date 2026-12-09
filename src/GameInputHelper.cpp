#include "GameInputHelper.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <string>
#include <vector>

#include "GamepadButtons.h"
#include "Logger.h"
#include "InputDiagnostics.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace GameInput::v3;

namespace {

constexpr GameInputKind kNormalizedReadingKinds =
    static_cast<GameInputKind>(
        GameInputKindGamepad |
        GameInputKindControllerAxis |
        GameInputKindControllerButton |
        GameInputKindControllerSwitch);
constexpr uint64_t kRecoveryThrottleMs = 750;
constexpr uint64_t kRecoveryProbeTimeoutMs = 2500;
constexpr uint64_t kRecoveryProbeIntervalMs = 100;
constexpr uint32_t kMaxConsecutiveRecoveryFailures = 6;
constexpr uint64_t kRecoveryCooldownMs = 15000;

// 判定 GameInputCreate 的失败是否属于系统运行库缺失或版本过旧（重建实例无法恢复）。
bool IsRuntimeUnavailableHresult(HRESULT hr) {
    return hr == E_NOINTERFACE ||
        hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ||
        hr == HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND) ||
        hr == REGDB_E_CLASSNOTREG;
}

std::string BytesToHex(const void* data, size_t size) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    const auto* bytes = static_cast<const uint8_t*>(data);
    std::string result(size * 2, '\0');
    for (size_t i = 0; i < size; ++i) {
        result[i * 2] = kHex[(bytes[i] >> 4) & 0x0F];
        result[i * 2 + 1] = kHex[bytes[i] & 0x0F];
    }
    return result;
}

bool IsAllZeroBytes(const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    return std::all_of(bytes, bytes + size, [](uint8_t value) {
        return value == 0;
    });
}

std::string GuidToCompactString(const GUID& guid) {
    char buffer[33];
    std::snprintf(
        buffer,
        sizeof(buffer),
        "%08lX%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X",
        static_cast<unsigned long>(guid.Data1),
        static_cast<unsigned>(guid.Data2),
        static_cast<unsigned>(guid.Data3),
        static_cast<unsigned>(guid.Data4[0]),
        static_cast<unsigned>(guid.Data4[1]),
        static_cast<unsigned>(guid.Data4[2]),
        static_cast<unsigned>(guid.Data4[3]),
        static_cast<unsigned>(guid.Data4[4]),
        static_cast<unsigned>(guid.Data4[5]),
        static_cast<unsigned>(guid.Data4[6]),
        static_cast<unsigned>(guid.Data4[7]));
    return buffer;
}

std::string BuildGameInputSnapshotId(const GameInputDeviceInfo& info) {
    if (!IsAllZeroBytes(info.deviceId.value, sizeof(info.deviceId.value))) {
        return BytesToHex(info.deviceId.value, sizeof(info.deviceId.value));
    }

    if (!IsAllZeroBytes(info.deviceRootId.value, sizeof(info.deviceRootId.value))) {
        return BytesToHex(info.deviceRootId.value, sizeof(info.deviceRootId.value));
    }

    char vidPid[16];
    std::snprintf(
        vidPid,
        sizeof(vidPid),
        "-%04X-%04X",
        static_cast<unsigned>(info.vendorId),
        static_cast<unsigned>(info.productId));
    return GuidToCompactString(info.containerId) + vidPid;
}

uint32_t MapGamepadButtons(const GameInputGamepadState& state) {
    uint32_t buttons = 0;
    if (state.buttons & GameInputGamepadDPadUp)          buttons |= CM_BTN_UP;
    if (state.buttons & GameInputGamepadDPadDown)        buttons |= CM_BTN_DOWN;
    if (state.buttons & GameInputGamepadDPadLeft)        buttons |= CM_BTN_LEFT;
    if (state.buttons & GameInputGamepadDPadRight)       buttons |= CM_BTN_RIGHT;
    if (state.buttons & GameInputGamepadA)               buttons |= CM_BTN_A;
    if (state.buttons & GameInputGamepadB)               buttons |= CM_BTN_B;
    if (state.buttons & GameInputGamepadX)               buttons |= CM_BTN_X;
    if (state.buttons & GameInputGamepadY)               buttons |= CM_BTN_Y;
    if (state.buttons & GameInputGamepadLeftShoulder)    buttons |= CM_BTN_LB;
    if (state.buttons & GameInputGamepadRightShoulder)   buttons |= CM_BTN_RB;
    if (state.buttons & GameInputGamepadLeftThumbstick)  buttons |= CM_BTN_L3;
    if (state.buttons & GameInputGamepadRightThumbstick) buttons |= CM_BTN_R3;
    if (state.buttons & GameInputGamepadMenu)            buttons |= CM_BTN_START;
    if (state.buttons & GameInputGamepadView)            buttons |= CM_BTN_BACK;
    return buttons;
}

uint32_t MapLabelToCmButton(GameInputLabel label) {
    switch (label) {
    case GameInputLabelXboxA:
    case GameInputLabelIconCross:
        return CM_BTN_A;
    case GameInputLabelXboxB:
    case GameInputLabelIconCircle:
        return CM_BTN_B;
    case GameInputLabelXboxX:
    case GameInputLabelIconSquare:
        return CM_BTN_X;
    case GameInputLabelXboxY:
    case GameInputLabelIconTriangle:
        return CM_BTN_Y;
    case GameInputLabelXboxLeftShoulder:
    case GameInputLabelLB:
    case GameInputLabelL1:
        return CM_BTN_LB;
    case GameInputLabelXboxRightShoulder:
    case GameInputLabelRB:
    case GameInputLabelR1:
        return CM_BTN_RB;
    case GameInputLabelXboxBack:
    case GameInputLabelXboxView:
    case GameInputLabelView:
    case GameInputLabelBack:
    case GameInputLabelSelect:
    case GameInputLabelShare:
        return CM_BTN_BACK;
    case GameInputLabelXboxStart:
    case GameInputLabelXboxMenu:
    case GameInputLabelMenu:
    case GameInputLabelStart:
    case GameInputLabelOptions:
        return CM_BTN_START;
    case GameInputLabelXboxGuide:
    case GameInputLabelGuide:
    case GameInputLabelHome:
    case GameInputLabelIconHome:
        return CM_BTN_GUIDE;
    case GameInputLabelXboxLeftStickButton:
    case GameInputLabelLSB:
    case GameInputLabelL3:
        return CM_BTN_L3;
    case GameInputLabelXboxRightStickButton:
    case GameInputLabelRSB:
    case GameInputLabelR3:
        return CM_BTN_R3;
    case GameInputLabelXboxPaddle1:
    case GameInputLabelPaddleLeft1:
        return CM_BTN_PADDLE_1;
    case GameInputLabelXboxPaddle2:
    case GameInputLabelPaddleLeft2:
        return CM_BTN_PADDLE_2;
    case GameInputLabelXboxPaddle3:
    case GameInputLabelPaddleRight1:
        return CM_BTN_PADDLE_3;
    case GameInputLabelXboxPaddle4:
    case GameInputLabelPaddleRight2:
        return CM_BTN_PADDLE_4;
    case GameInputLabelXboxDPadUp:
    case GameInputLabelUp:
    case GameInputLabelArrowUp:
    case GameInputLabelIconDPadUp:
        return CM_BTN_UP;
    case GameInputLabelXboxDPadDown:
    case GameInputLabelDown:
    case GameInputLabelArrowDown:
    case GameInputLabelIconDPadDown:
        return CM_BTN_DOWN;
    case GameInputLabelXboxDPadLeft:
    case GameInputLabelLeft:
    case GameInputLabelArrowLeft:
    case GameInputLabelIconDPadLeft:
        return CM_BTN_LEFT;
    case GameInputLabelXboxDPadRight:
    case GameInputLabelRight:
    case GameInputLabelArrowRight:
    case GameInputLabelIconDPadRight:
        return CM_BTN_RIGHT;
    default:
        return 0;
    }
}

bool IsLeftTriggerLabel(GameInputLabel label) {
    switch (label) {
    case GameInputLabelXboxLeftTrigger:
    case GameInputLabelLT:
    case GameInputLabelL2:
        return true;
    default:
        return false;
    }
}

bool IsRightTriggerLabel(GameInputLabel label) {
    switch (label) {
    case GameInputLabelXboxRightTrigger:
    case GameInputLabelRT:
    case GameInputLabelR2:
        return true;
    default:
        return false;
    }
}

bool IsSonyDevice(const GameInputHelper::DeviceEntry& entry) {
    return entry.vendorId == 0x054C;
}

bool IsDualSenseFamily(const GameInputHelper::DeviceEntry& entry) {
    return entry.vendorId == 0x054C && (entry.productId == 0x0CE6 || entry.productId == 0x0DF2);
}

bool SwitchPositionContains(GameInputSwitchPosition current, GameInputSwitchPosition wanted) {
    switch (wanted) {
    case GameInputSwitchUp:
        return current == GameInputSwitchUp || current == GameInputSwitchUpLeft || current == GameInputSwitchUpRight;
    case GameInputSwitchDown:
        return current == GameInputSwitchDown || current == GameInputSwitchDownLeft || current == GameInputSwitchDownRight;
    case GameInputSwitchLeft:
        return current == GameInputSwitchLeft || current == GameInputSwitchUpLeft || current == GameInputSwitchDownLeft;
    case GameInputSwitchRight:
        return current == GameInputSwitchRight || current == GameInputSwitchUpRight || current == GameInputSwitchDownRight;
    default:
        return current == wanted;
    }
}

bool SwitchLooksLikeDpad(const GameInputControllerSwitchInfo& info) {
    for (const auto label : info.labels) {
        const uint32_t cm = MapLabelToCmButton(label);
        if (cm == CM_BTN_UP || cm == CM_BTN_DOWN || cm == CM_BTN_LEFT || cm == CM_BTN_RIGHT) {
            return true;
        }
    }
    return false;
}

void ApplyDpadSwitch(uint32_t& buttons, GameInputSwitchPosition position) {
    switch (position) {
    case GameInputSwitchUp:
        buttons |= CM_BTN_UP;
        break;
    case GameInputSwitchUpRight:
        buttons |= (CM_BTN_UP | CM_BTN_RIGHT);
        break;
    case GameInputSwitchRight:
        buttons |= CM_BTN_RIGHT;
        break;
    case GameInputSwitchDownRight:
        buttons |= (CM_BTN_DOWN | CM_BTN_RIGHT);
        break;
    case GameInputSwitchDown:
        buttons |= CM_BTN_DOWN;
        break;
    case GameInputSwitchDownLeft:
        buttons |= (CM_BTN_DOWN | CM_BTN_LEFT);
        break;
    case GameInputSwitchLeft:
        buttons |= CM_BTN_LEFT;
        break;
    case GameInputSwitchUpLeft:
        buttons |= (CM_BTN_UP | CM_BTN_LEFT);
        break;
    default:
        break;
    }
}

float ResolveAxisValue(
    const GameInputHelper::ControllerAxisBinding& binding,
    const std::vector<float>& axes,
    const std::vector<uint8_t>& buttons,
    const std::vector<GameInputSwitchPosition>& switches) {
    float value = 0.0f;

    switch (binding.elementKind) {
    case GameInputElementKindAxis:
        if (binding.index < axes.size()) {
            value = axes[binding.index];
        }
        break;
    case GameInputElementKindButton:
        if (binding.fromTwoButtons) {
            const bool minPressed =
                binding.buttonMinIndexValue < buttons.size() && buttons[binding.buttonMinIndexValue] != 0;
            const bool maxPressed = binding.index < buttons.size() && buttons[binding.index] != 0;
            if (minPressed != maxPressed) {
                value = maxPressed ? 1.0f : -1.0f;
            }
        } else if (binding.index < buttons.size() && buttons[binding.index] != 0) {
            value = 1.0f;
        }
        break;
    case GameInputElementKindSwitch:
        if (binding.index < switches.size() && SwitchPositionContains(switches[binding.index], binding.referenceDirection)) {
            value = 1.0f;
        }
        break;
    default:
        break;
    }

    if (binding.isInverted) {
        value = -value;
    }
    return value;
}

bool ResolveButtonPressed(
    const GameInputHelper::ControllerButtonBinding& binding,
    const std::vector<float>& axes,
    const std::vector<uint8_t>& buttons,
    const std::vector<GameInputSwitchPosition>& switches) {
    switch (binding.elementKind) {
    case GameInputElementKindButton:
        return binding.index < buttons.size() && buttons[binding.index] != 0;
    case GameInputElementKindAxis:
        if (binding.index >= axes.size()) return false;
        return binding.isInverted ? axes[binding.index] < -0.5f : axes[binding.index] > 0.5f;
    case GameInputElementKindSwitch:
        return binding.index < switches.size() && SwitchPositionContains(switches[binding.index], binding.switchPosition);
    default:
        return false;
    }
}

void ApplyControllerSupplementButtons(
    const GameInputHelper::DeviceEntry& entry,
    const std::vector<uint8_t>& buttons,
    uint32_t& outButtons,
    float& outLeftTrigger,
    float& outRightTrigger) {
    for (size_t i = 0; i < entry.controllerButtonLabels.size() && i < buttons.size(); ++i) {
        if (!buttons[i]) continue;

        outButtons |= MapLabelToCmButton(entry.controllerButtonLabels[i]);

        if (outLeftTrigger <= 0.0f && IsLeftTriggerLabel(entry.controllerButtonLabels[i])) {
            outLeftTrigger = 1.0f;
        }
        if (outRightTrigger <= 0.0f && IsRightTriggerLabel(entry.controllerButtonLabels[i])) {
            outRightTrigger = 1.0f;
        }
    }

    if (IsSonyDevice(entry)) {
        if (buttons.size() > 12 && buttons[12]) outButtons |= CM_BTN_GUIDE;
        if (buttons.size() > 13 && buttons[13]) outButtons |= CM_BTN_TOUCHPAD;
        if (buttons.size() > 14 && buttons[14]) outButtons |= CM_BTN_MUTE;
    }
}

void ApplyControllerState(
    const GameInputHelper::DeviceEntry& entry,
    const std::vector<float>& axes,
    const std::vector<uint8_t>& buttons,
    const std::vector<GameInputSwitchPosition>& switches,
    GameInputHelper::NormalizedState& outState) {
    outState.sourceKind = GameInputKindController;
    outState.usedControllerFallback = true;

    for (const auto& binding : entry.axisBindings) {
        const float value = ResolveAxisValue(binding, axes, buttons, switches);
        switch (binding.target) {
        case GameInputHelper::ControllerAxisBinding::Target::LeftStickX:
            outState.leftThumbstickX = value;
            break;
        case GameInputHelper::ControllerAxisBinding::Target::LeftStickY:
            outState.leftThumbstickY = value;
            break;
        case GameInputHelper::ControllerAxisBinding::Target::RightStickX:
            outState.rightThumbstickX = value;
            break;
        case GameInputHelper::ControllerAxisBinding::Target::RightStickY:
            outState.rightThumbstickY = value;
            break;
        case GameInputHelper::ControllerAxisBinding::Target::LeftTrigger:
            outState.leftTrigger = std::clamp(value, 0.0f, 1.0f);
            break;
        case GameInputHelper::ControllerAxisBinding::Target::RightTrigger:
            outState.rightTrigger = std::clamp(value, 0.0f, 1.0f);
            break;
        }
    }

    for (const auto& binding : entry.buttonBindings) {
        if (ResolveButtonPressed(binding, axes, buttons, switches)) {
            outState.buttons |= binding.cmMask;
        }
    }

    ApplyControllerSupplementButtons(entry, buttons, outState.buttons, outState.leftTrigger, outState.rightTrigger);

    const uint32_t dpadMask = CM_BTN_UP | CM_BTN_DOWN | CM_BTN_LEFT | CM_BTN_RIGHT;
    if ((outState.buttons & dpadMask) == 0) {
        for (size_t i = 0; i < entry.controllerSwitchInfo.size() && i < switches.size(); ++i) {
            if (!SwitchLooksLikeDpad(entry.controllerSwitchInfo[i])) continue;
            ApplyDpadSwitch(outState.buttons, switches[i]);
        }
    }
}

bool ReadingMatchesDevice(const GameInputHelper::DeviceEntry& entry, IGameInputReading* reading) {
    IGameInputDevice* readingDevice = nullptr;
    reading->GetDevice(&readingDevice);
    const bool matches = (readingDevice == nullptr) || (readingDevice == entry.device);
    if (readingDevice) {
        readingDevice->Release();
    }
    return matches;
}

bool TryBuildNormalizedState(
    const GameInputHelper::DeviceEntry& entry,
    IGameInputReading* reading,
    GameInputHelper::NormalizedState& outState) {
    if (!reading) return false;
    if (!ReadingMatchesDevice(entry, reading)) return false;

    const GameInputKind inputKind = reading->GetInputKind();

    if ((entry.supportedInput & GameInputKindGamepad) && (inputKind & GameInputKindGamepad)) {
        GameInputGamepadState state = {};
        if (reading->GetGamepadState(&state)) {
            outState = {};
            outState.sourceKind = GameInputKindGamepad;
            outState.leftThumbstickX = state.leftThumbstickX;
            outState.leftThumbstickY = state.leftThumbstickY;
            outState.rightThumbstickX = state.rightThumbstickX;
            outState.rightThumbstickY = state.rightThumbstickY;
            outState.leftTrigger = state.leftTrigger;
            outState.rightTrigger = state.rightTrigger;
            outState.buttons = MapGamepadButtons(state);

            if ((entry.supportedInput & GameInputKindController) &&
                !entry.controllerButtonLabels.empty() &&
                (inputKind & GameInputKindController)) {
                const uint32_t buttonCount = reading->GetControllerButtonCount();
                if (buttonCount > 0) {
                    std::vector<uint8_t> buttons(buttonCount);
                    reading->GetControllerButtonState(buttonCount, reinterpret_cast<bool*>(buttons.data()));
                    ApplyControllerSupplementButtons(entry, buttons, outState.buttons, outState.leftTrigger, outState.rightTrigger);
                }
            }
            return true;
        }
    }

    if (!(entry.supportedInput & GameInputKindController) || !(inputKind & GameInputKindController)) {
        return false;
    }

    outState = {};

    const uint32_t axisCount = reading->GetControllerAxisCount();
    const uint32_t buttonCount = reading->GetControllerButtonCount();
    const uint32_t switchCount = reading->GetControllerSwitchCount();

    std::vector<float> axes(axisCount);
    std::vector<uint8_t> buttons(buttonCount);
    std::vector<GameInputSwitchPosition> switches(switchCount, GameInputSwitchCenter);

    if (axisCount > 0) {
        reading->GetControllerAxisState(axisCount, axes.data());
    }
    if (buttonCount > 0) {
        reading->GetControllerButtonState(buttonCount, reinterpret_cast<bool*>(buttons.data()));
    }
    if (switchCount > 0) {
        reading->GetControllerSwitchState(switchCount, switches.data());
    }

    ApplyControllerState(entry, axes, buttons, switches, outState);
    return true;
}

} // namespace

GameInputHelper g_gameInputHelper;

GameInputHelper& GameInputHelper::Instance() {
    return g_gameInputHelper;
}

GameInputHelper::~GameInputHelper() {
    Shutdown();
}

bool GameInputHelper::Initialize() {
    // 生命周期锁只供初始化/关闭使用，UI 的读写查询不获取它。
    std::lock_guard lifecycleLock(m_lifecycleMutex);
    {
        std::lock_guard lock(m_mutex);
        if (m_gameInput) return true;
        if (m_shutdownRequested) return false;
    }

    IGameInput* gameInput = nullptr;
    HRESULT hr = GameInputCreate(&gameInput);
    {
        std::lock_guard lock(m_mutex);
        m_initializationResult = hr;
        m_acceptDeviceCallbacks = SUCCEEDED(hr);
    }
    if (FAILED(hr)) {
        char message[160];
        snprintf(message, sizeof(message), "[GameInput] GameInputCreate failed: HRESULT=0x%08X", static_cast<unsigned>(hr));
        LogToFrontend(message, "error");
        if (IsRuntimeUnavailableHresult(hr)) {
            LogToFrontend(hr == E_NOINTERFACE
                ? "[GameInput] Installed runtime does not support the required interface. "
                  "Install or update GameInput Redistributable, then restart ControllerMeta."
                : "[GameInput] GameInput runtime is missing or not installed on this system. "
                  "Install GameInput Redistributable, then restart ControllerMeta.", "warn");
        }
        return false;
    }

    GameInputCallbackToken deviceToken = 0;
    hr = gameInput->RegisterDeviceCallback(
        nullptr, GameInputKindGamepad | GameInputKindController,
        GameInputDeviceConnected, GameInputAsyncEnumeration, this, OnDeviceStatusChanged, &deviceToken);
    if (SUCCEEDED(hr)) {
        gameInput->SetFocusPolicy(GameInputFocusPolicy::GameInputEnableBackgroundInput);
    }
    {
        std::lock_guard lock(m_mutex);
        m_initializationResult = hr;
        if (SUCCEEDED(hr)) {
            m_gameInput = gameInput;
            m_deviceToken = deviceToken;
            ++m_runtimeGeneration;
        } else {
            m_acceptDeviceCallbacks = false;
        }
    }
    if (FAILED(hr)) {
        gameInput->Release();
        char message[192];
        snprintf(message, sizeof(message), "[GameInput] RegisterDeviceCallback failed: HRESULT=0x%08X", static_cast<unsigned>(hr));
        LogToFrontend(message, "error");
        return false;
    }

    char message[256];
    snprintf(message, sizeof(message),
        "[GameInput][Scan] Device callback registered: token=%llu, kinds=Gamepad|Controller, enumeration=async, backgroundInput=requested",
        static_cast<unsigned long long>(deviceToken));
    LogToFrontend(message, "info");
    return true;
}

void GameInputHelper::Shutdown() {
    std::future<void> recoveryTask;
    {
        std::lock_guard lock(m_mutex);
        m_shutdownRequested = true;
        recoveryTask = std::move(m_recoveryTask);
    }
    if (recoveryTask.valid()) recoveryTask.get();
    ShutdownConnection();
}

void GameInputHelper::ShutdownConnection() {
    std::lock_guard lifecycleLock(m_lifecycleMutex);
    std::unique_lock callbackLock(m_callbackLifecycleMutex);
    IGameInput* gameInput = nullptr;
    GameInputCallbackToken deviceToken = 0;
    std::vector<DeviceEntry> devices;
    std::vector<GameInputCallbackToken> readingTokens;
    {
        std::lock_guard lock(m_mutex);
        if (!m_gameInput) return;
        // 先撤下可见端点，使 UI 在运行库释放缓慢时直接得到“不可用”，而不是等待同一把锁。
        m_acceptDeviceCallbacks = false;
        gameInput = m_gameInput;
        m_gameInput = nullptr;
        deviceToken = m_deviceToken;
        m_deviceToken = 0;
        devices.swap(m_devices);
        readingTokens.swap(m_readingTokens);
        ++m_runtimeGeneration;
    }

    LogToFrontend("[GameInput] Shutting down...", "debug");
    if (deviceToken != 0 && !gameInput->UnregisterCallback(deviceToken)) {
        LogToFrontend("[GameInput] Device callback unregister failed.", "error");
    }
    for (const auto token : readingTokens) {
        if (!gameInput->UnregisterCallback(token)) {
            LogToFrontend("[GameInput] Reading callback unregister failed during shutdown.", "error");
        }
    }
    // 回调上下文已安全停用；释放运行库可能很慢，不能让 UI 注销旧令牌时跟着等待。
    callbackLock.unlock();
    GameInputRumbleParams zero = {};
    for (auto& entry : devices) {
        if (!entry.device) continue;
        if (entry.rumbleSubmitted) entry.device->SetRumbleState(&zero);
        entry.device->Release();
    }
    // 服务异常时这些调用可能等待数秒，不能持有 UI / 采集共享锁。
    gameInput->Release();
}

void GameInputHelper::Update() {
    // Device and reading callbacks drive the current implementation.
}

uint64_t GameInputHelper::GetRuntimeGeneration() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_runtimeGeneration;
}

bool GameInputHelper::IsRuntimeUnsupported() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return IsRuntimeUnavailableHresult(m_initializationResult);
}

void GameInputHelper::EnsureDeviceAvailable(const GUID& containerId) {
    if (containerId == GUID_NULL) return;

    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_shutdownRequested) return;
    // 系统缺少运行库或版本过旧时，反复释放/创建不会改变结果，需要安装或更新运行库后重启程序。
    if (IsRuntimeUnavailableHresult(m_initializationResult)) return;

    if (HasContainerEndpointLocked(containerId)) {
        m_consecutiveRecoveryFailures = 0;
        m_recoveryCooldownUntilMs = 0;
        return;
    }

    const uint64_t now = GetTickCount64();
    if (now < m_recoveryCooldownUntilMs) return;
    if (m_recoveryCooldownUntilMs != 0) {
        m_recoveryCooldownUntilMs = 0;
        m_consecutiveRecoveryFailures = 0;
    }
    if (m_recoveryInProgress || now - m_lastRecoveryStartMs < kRecoveryThrottleMs) return;

    // inProgress 清除后日志收尾仍可能执行；只回收已经完全结束的任务。
    if (m_recoveryTask.valid()) {
        if (m_recoveryTask.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return;
        m_recoveryTask.get();
    }

    m_recoveryInProgress = true;
    m_lastRecoveryStartMs = now;
    m_recoveryTargetContainer = containerId;
    try {
        m_recoveryTask = std::async(std::launch::async, [this, containerId] { RunRecovery(containerId); });
    } catch (...) {
        m_recoveryInProgress = false;
        ++m_consecutiveRecoveryFailures;
        LogToFrontend("[GameInput][Recovery] Failed to start recovery worker.", "error");
    }
}

void GameInputHelper::RunRecovery(GUID targetContainer) {
    bool alreadyRecovered = false;
    uint64_t attempt = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        alreadyRecovered = m_shutdownRequested || HasContainerEndpointLocked(targetContainer);
    }

    if (!alreadyRecovered) {
        // 服务查询在后台完成；挂起状态下重建运行库不能修复服务，只会重复等待 IPC。
        const auto service = QueryGameInputServiceHealth();
        bool reportBlocked = false;
        {
            std::lock_guard lock(m_mutex);
            m_recoveryServiceQueryError = service.queryError;
            reportBlocked = m_recoveryBlockedServiceState != service.state;
            m_recoveryBlockedServiceState = service.recoveryAllowed ? 0 : service.state;
            if (!service.recoveryAllowed) {
                m_recoveryCooldownUntilMs = GetTickCount64() + kRecoveryCooldownMs;
                m_recoveryInProgress = false;
            } else {
                attempt = ++m_recoveryAttemptCount;
            }
        }
        if (!service.recoveryAllowed) {
            if (reportBlocked) {
                LogToFrontend("[GameInput][Recovery] Runtime rebuild paused: GameInput service is pending. "
                    "Service health will be checked again in 15 seconds. If the condition persists, restart Windows.", "warn");
            }
            return;
        }
        char message[260];
        snprintf(message, sizeof(message),
            "[GameInput][Recovery] Missing endpoint for container=%s; restarting runtime (attempt=%llu).",
            GuidToCompactString(targetContainer).c_str(),
            static_cast<unsigned long long>(attempt));
        LogToFrontend(message, "warn");

        // GameInput 的首次异步枚举可能漏掉已连接设备；重建运行库实例可强制重新枚举。
        ShutdownConnection();

        bool shouldInitialize = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            shouldInitialize = !m_shutdownRequested;
        }
        if (shouldInitialize) {
            Sleep(100);
            Initialize();

            IGameInput* gameInput = nullptr;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                gameInput = m_gameInput;
                if (gameInput) gameInput->AddRef();
            }
            if (gameInput) {
                IGameInputReading* reading = nullptr;
                gameInput->GetCurrentReading(
                    GameInputKindGamepad | GameInputKindController,
                    nullptr,
                    &reading);
                if (reading) reading->Release();

                const uint64_t deadline = GetTickCount64() + kRecoveryProbeTimeoutMs;
                while (GetTickCount64() < deadline) {
                    {
                        std::lock_guard<std::mutex> lock(m_mutex);
                        if (m_shutdownRequested || HasContainerEndpointLocked(targetContainer)) break;
                    }
                    Sleep(kRecoveryProbeIntervalMs);
                }
                gameInput->Release();
            }
        }
    }

    bool recovered = false;
    uint64_t generation = 0;
    bool shuttingDown = false;
    uint32_t consecutiveFailures = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        recovered = HasContainerEndpointLocked(targetContainer);
        const auto* entry = FindRumbleDeviceLocked(targetContainer);
        generation = entry ? entry->generation : 0;
        shuttingDown = m_shutdownRequested;
        m_recoveryInProgress = false;

        if (recovered) {
            ++m_recoverySuccessCount;
            m_consecutiveRecoveryFailures = 0;
            m_recoveryCooldownUntilMs = 0;
        } else if (!shuttingDown) {
            ++m_consecutiveRecoveryFailures;
            if (m_consecutiveRecoveryFailures >= kMaxConsecutiveRecoveryFailures) {
                m_recoveryCooldownUntilMs = GetTickCount64() + kRecoveryCooldownMs;
            }
        }
        consecutiveFailures = m_consecutiveRecoveryFailures;
    }

    if (shuttingDown) return;
    char message[280];
    if (recovered) {
        snprintf(message, sizeof(message),
            "[GameInput][Recovery] Endpoint restored: container=%s, generation=%llu, attempts=%llu, consecutiveFailures cleared.",
            GuidToCompactString(targetContainer).c_str(),
            static_cast<unsigned long long>(generation),
            static_cast<unsigned long long>(attempt));
        LogToFrontend(message, "info");
    } else {
        snprintf(message, sizeof(message),
            "[GameInput][Recovery] Endpoint still missing: container=%s, attempt=%llu, consecutiveFailures=%u.",
            GuidToCompactString(targetContainer).c_str(),
            static_cast<unsigned long long>(attempt),
            consecutiveFailures);
        LogToFrontend(message, "warn");
    }
}

GameInputHelper::DeviceEntry* GameInputHelper::FindRumbleDeviceLocked(const GUID& containerId) {
    if (containerId == GUID_NULL) return nullptr;
    DeviceEntry* best = nullptr;
    int bestScore = -1;
    bool ambiguous = false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;
        // 同一容器可能暴露多个接口；优先选择能力更完整的唯一端点，平分时拒绝猜测。
        const int score = 2 * std::popcount(static_cast<unsigned>(entry.supportedRumbleMotors)) +
            ((entry.supportedInput & GameInputKindGamepad) ? 1 : 0);
        if (score > bestScore) {
            best = &entry;
            bestScore = score;
            ambiguous = false;
        } else if (score == bestScore) {
            ambiguous = true;
        }
    }
    return ambiguous ? nullptr : best;
}

bool GameInputHelper::HasContainerEndpointLocked(const GUID& containerId) const {
    if (containerId == GUID_NULL) return false;
    return std::any_of(m_devices.begin(), m_devices.end(), [&](const DeviceEntry& entry) {
        return entry.containerId == containerId;
    });
}

uint64_t GameInputHelper::GetRumbleGeneration(const GUID& containerId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto* entry = FindRumbleDeviceLocked(containerId);
    return entry ? entry->generation : 0;
}

uint64_t GameInputHelper::GetDeviceSetGeneration() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_deviceSetGeneration;
}

bool GameInputHelper::GetRumbleCapabilities(const GUID& containerId, unsigned& motors) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto* entry = FindRumbleDeviceLocked(containerId);
    motors = entry ? static_cast<unsigned>(entry->supportedRumbleMotors) : 0;
    return entry != nullptr;
}

bool GameInputHelper::HasMotion(const GUID& containerId) const {
    if (containerId == GUID_NULL) return false;
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::any_of(m_devices.begin(), m_devices.end(), [&](const DeviceEntry& entry) {
        return entry.containerId == containerId && (entry.supportedInput & GameInputKindSensors) != 0;
    });
}

std::string GameInputHelper::GetDiagnosticsJSON(const GUID& containerId) {
    using namespace rapidjson;
    struct Endpoint {
        DeviceSnapshot identity;
        uint64_t generation;
        unsigned status;
        int family = 0;
        HRESULT infoResult;
        bool submitted;
        uint64_t submissionCount;
        GameInputRumbleParams lastRumbleParams;
    };
    std::vector<Endpoint> endpoints;
    bool initialized = false;
    HRESULT initializationResult;
    uint64_t selectedGeneration = 0;
    uint64_t runtimeGeneration = 0;
    uint64_t recoveryAttemptCount = 0;
    uint64_t recoverySuccessCount = 0;
    uint32_t consecutiveRecoveryFailures = 0;
    uint64_t recoveryCooldownRemainingMs = 0;
    GUID recoveryTargetContainer = GUID_NULL;
    bool recoveryInProgress = false;
    uint32_t recoveryBlockedServiceState = 0;
    uint32_t recoveryServiceQueryError = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        initialized = m_gameInput != nullptr;
        initializationResult = m_initializationResult;
        runtimeGeneration = m_runtimeGeneration;
        recoveryAttemptCount = m_recoveryAttemptCount;
        recoverySuccessCount = m_recoverySuccessCount;
        consecutiveRecoveryFailures = m_consecutiveRecoveryFailures;
        const uint64_t now = GetTickCount64();
        if (m_recoveryCooldownUntilMs > now) {
            recoveryCooldownRemainingMs = m_recoveryCooldownUntilMs - now;
        }
        recoveryTargetContainer = m_recoveryTargetContainer;
        recoveryInProgress = m_recoveryInProgress;
        recoveryBlockedServiceState = m_recoveryBlockedServiceState;
        recoveryServiceQueryError = m_recoveryServiceQueryError;
        const auto* selected = FindRumbleDeviceLocked(containerId);
        selectedGeneration = selected ? selected->generation : 0;
        endpoints.reserve(m_devices.size());
        for (const auto& entry : m_devices) {
            Endpoint endpoint = {};
            endpoint.identity.containerId = entry.containerId;
            endpoint.identity.vendorId = entry.vendorId;
            endpoint.identity.productId = entry.productId;
            endpoint.identity.supportedInput = entry.supportedInput;
            endpoint.identity.supportedRumbleMotors = entry.supportedRumbleMotors;
            endpoint.generation = entry.generation;
            endpoint.submitted = entry.rumbleSubmitted;
            endpoint.submissionCount = entry.rumbleSubmissionCount;
            endpoint.lastRumbleParams = entry.lastRumbleParams;
            endpoint.status = static_cast<unsigned>(entry.device->GetDeviceStatus());
            const GameInputDeviceInfo* info = nullptr;
            endpoint.infoResult = entry.device->GetDeviceInfo(&info);
            if (SUCCEEDED(endpoint.infoResult) && info) {
                endpoint.identity.pnpPath = info->pnpPath ? info->pnpPath : "";
                endpoint.identity.displayName = info->displayName ? info->displayName : "";
                endpoint.family = static_cast<int>(info->deviceFamily);
            } else if (SUCCEEDED(endpoint.infoResult)) {
                endpoint.infoResult = E_POINTER;
            }
            endpoints.push_back(std::move(endpoint));
        }
    }

    // 锁内仅保存设备快照；所有诊断分类和 JSON 序列化都在锁外进行。
    Document doc(kObjectType);
    auto& allocator = doc.GetAllocator();
    doc.AddMember("initialized", initialized, allocator);
    doc.AddMember("initializationHresult", static_cast<unsigned>(initializationResult), allocator);
    doc.AddMember("selectedContainer", Value(GuidToCompactString(containerId).c_str(), allocator), allocator);
    doc.AddMember("selectedGeneration", Value(std::to_string(selectedGeneration).c_str(), allocator), allocator);
    doc.AddMember("runtimeGeneration", Value(std::to_string(runtimeGeneration).c_str(), allocator), allocator);
    Value recovery(kObjectType);
    recovery.AddMember("inProgress", recoveryInProgress, allocator);
    recovery.AddMember("blockedServiceState", recoveryBlockedServiceState, allocator);
    recovery.AddMember("serviceQueryError", recoveryServiceQueryError, allocator);
    recovery.AddMember("attemptCount", Value(std::to_string(recoveryAttemptCount).c_str(), allocator), allocator);
    recovery.AddMember("successCount", Value(std::to_string(recoverySuccessCount).c_str(), allocator), allocator);
    recovery.AddMember("consecutiveFailures", consecutiveRecoveryFailures, allocator);
    recovery.AddMember("cooldownRemainingMs", Value(std::to_string(recoveryCooldownRemainingMs).c_str(), allocator), allocator);
    recovery.AddMember("targetContainer", Value(GuidToCompactString(recoveryTargetContainer).c_str(), allocator), allocator);
    doc.AddMember("recovery", recovery, allocator);
    unsigned matches = 0;
    Value devices(kArrayType);
    for (const auto& endpoint : endpoints) {
        const auto& identity = endpoint.identity;
        const bool matchesContainer = containerId != GUID_NULL && identity.containerId == containerId;
        if (matchesContainer) ++matches;
        Value device(kObjectType);
        device.AddMember("vendorId", identity.vendorId, allocator);
        device.AddMember("productId", identity.productId, allocator);
        device.AddMember("containerId", Value(GuidToCompactString(identity.containerId).c_str(), allocator), allocator);
        device.AddMember("containerMissing", identity.containerId == GUID_NULL, allocator);
        device.AddMember("matchesSelectedContainer", matchesContainer, allocator);
        device.AddMember("selectedForRumble", selectedGeneration != 0 && endpoint.generation == selectedGeneration, allocator);
        device.AddMember("generation", Value(std::to_string(endpoint.generation).c_str(), allocator), allocator);
        device.AddMember("status", endpoint.status, allocator);
        device.AddMember("family", endpoint.family, allocator);
        device.AddMember("supportedInput", static_cast<unsigned>(identity.supportedInput), allocator);
        device.AddMember("supportedRumbleMotors", static_cast<unsigned>(identity.supportedRumbleMotors), allocator);
        device.AddMember("rumbleSubmitted", endpoint.submitted, allocator);
        device.AddMember("submissionCount", Value(std::to_string(endpoint.submissionCount).c_str(), allocator), allocator);
        Value params(kObjectType);
        params.AddMember("left", endpoint.lastRumbleParams.lowFrequency, allocator);
        params.AddMember("right", endpoint.lastRumbleParams.highFrequency, allocator);
        params.AddMember("triggerLeft", endpoint.lastRumbleParams.leftTrigger, allocator);
        params.AddMember("triggerRight", endpoint.lastRumbleParams.rightTrigger, allocator);
        device.AddMember("lastSubmitted", params, allocator);
        device.AddMember("deviceInfoHresult", static_cast<unsigned>(endpoint.infoResult), allocator);
        device.AddMember("pnpPath", Value(identity.pnpPath.c_str(), allocator), allocator);
        device.AddMember("displayName", Value(identity.displayName.c_str(), allocator), allocator);
        devices.PushBack(device, allocator);
    }
    const char* resolution = !initialized ? "not_initialized" :
        containerId == GUID_NULL ? "selected_container_missing" :
        matches == 0 ? "no_matching_container" :
        selectedGeneration == 0 ? "ambiguous_endpoints" : "unique_endpoint";
    doc.AddMember("resolution", Value(resolution, allocator), allocator);
    doc.AddMember("matchingContainerCount", matches, allocator);
    doc.AddMember("endpoints", devices, allocator);
    StringBuffer buffer;
    Writer<StringBuffer> writer(buffer);
    doc.Accept(writer);
    return buffer.GetString();
}

bool GameInputHelper::SetRumble(const GUID& containerId, float lowFreq, float highFreq, float leftTrigger, float rightTrigger,
                              uint64_t expectedGeneration) {
    std::lock_guard<std::mutex> lock(m_mutex);
    DeviceEntry* target = nullptr;
    if (expectedGeneration != 0 && containerId != GUID_NULL) {
        for (auto& entry : m_devices) {
            if (entry.containerId == containerId && entry.generation == expectedGeneration) {
                target = &entry;
                break;
            }
        }
    } else {
        target = FindRumbleDeviceLocked(containerId);
    }
    if (!target) return false;

    // 无马达能力时保留双通道协议回退；已经提交过的输出仍需发送停止包。
    if (target->supportedRumbleMotors == GameInputRumbleNone && !target->rumbleSubmitted) {
        return false;
    }
    GameInputRumbleParams params = {};
    params.lowFrequency = std::clamp(lowFreq, 0.0f, 1.0f);
    params.highFrequency = std::clamp(highFreq, 0.0f, 1.0f);
    // GameInput 会把缺失的扳机马达模拟为握把震动，必须逐路屏蔽不支持的扳机通道。
    params.leftTrigger = (target->supportedRumbleMotors & GameInputRumbleLeftTrigger)
        ? std::clamp(leftTrigger, 0.0f, 1.0f) : 0.0f;
    params.rightTrigger = (target->supportedRumbleMotors & GameInputRumbleRightTrigger)
        ? std::clamp(rightTrigger, 0.0f, 1.0f) : 0.0f;
    target->device->SetRumbleState(&params);
    ++target->rumbleSubmissionCount;
    target->lastRumbleParams = params;
    target->rumbleSubmitted = params.lowFrequency > 0 || params.highFrequency > 0 ||
        params.leftTrigger > 0 || params.rightTrigger > 0;
    // 此 API 返回 void；这里只表示提交指令，不代表已确认实体马达执行。
    return true;
}

bool GameInputHelper::GetTriggers(const GUID& containerId, float& outLT, float& outRT) {
    NormalizedState state;
    if (!GetCurrentState(containerId, state)) {
        return false;
    }

    outLT = state.leftTrigger;
    outRT = state.rightTrigger;
    return true;
}

bool GameInputHelper::GetGamepadState(const GUID& containerId, GameInputGamepadState& outState) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;
        if (!(entry.supportedInput & GameInputKindGamepad)) continue;

        IGameInputReading* reading = nullptr;
        if (SUCCEEDED(m_gameInput->GetCurrentReading(GameInputKindGamepad, entry.device, &reading))) {
            const bool ok = reading->GetGamepadState(&outState);
            reading->Release();
            return ok;
        }
    }
    return false;
}

std::vector<GameInputHelper::DeviceSnapshot> GameInputHelper::GetDeviceSnapshots() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<DeviceSnapshot> snapshots;
    snapshots.reserve(m_devices.size());

    for (const auto& entry : m_devices) {
        if (!entry.device) {
            continue;
        }

        const GameInputDeviceInfo* info = nullptr;
        if (FAILED(entry.device->GetDeviceInfo(&info)) || !info) {
            continue;
        }

        DeviceSnapshot snapshot;
        snapshot.id = BuildGameInputSnapshotId(*info);
        snapshot.displayName = info->displayName ? info->displayName : "";
        snapshot.pnpPath = info->pnpPath ? info->pnpPath : "";
        snapshot.containerId = info->containerId;
        snapshot.vendorId = info->vendorId;
        snapshot.productId = info->productId;
        snapshot.revisionNumber = info->revisionNumber;
        snapshot.supportedInput = info->supportedInput;
        snapshot.supportedRumbleMotors = info->supportedRumbleMotors;
        snapshots.push_back(std::move(snapshot));
    }

    return snapshots;
}

bool GameInputHelper::GetCurrentState(const GUID& containerId, NormalizedState& outState) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;

        if (!(entry.supportedInput & GameInputKindGamepad) && !(entry.supportedInput & GameInputKindController)) {
            return false;
        }

        IGameInputReading* reading = nullptr;
        if (SUCCEEDED(m_gameInput->GetCurrentReading(kNormalizedReadingKinds, entry.device, &reading))) {
            const bool ok = TryBuildNormalizedState(entry, reading, outState);
            reading->Release();
            return ok;
        }

        return false;
    }

    return false;
}

bool GameInputHelper::GetStateFromReading(const GUID& containerId, IGameInputReading* reading, NormalizedState& outState) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput || !reading) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;
        return TryBuildNormalizedState(entry, reading, outState);
    }
    return false;
}

bool GameInputHelper::GetCurrentReading(
    const GUID& containerId,
    GameInputKind inputKind,
    IGameInputReading** outReading) {
    if (outReading) {
        *outReading = nullptr;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput || !outReading) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;
        return SUCCEEDED(m_gameInput->GetCurrentReading(inputKind, entry.device, outReading)) && *outReading != nullptr;
    }
    return false;
}

bool GameInputHelper::GetNextReading(
    const GUID& containerId,
    GameInputKind inputKind,
    IGameInputReading* referenceReading,
    IGameInputReading** outReading) {
    if (outReading) {
        *outReading = nullptr;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput || !referenceReading || !outReading) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;
        return SUCCEEDED(m_gameInput->GetNextReading(referenceReading, inputKind, entry.device, outReading)) && *outReading != nullptr;
    }
    return false;
}

bool GameInputHelper::GetControllerButtons(const GUID& containerId, std::vector<uint8_t>& outButtons) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;

        IGameInputReading* reading = nullptr;
        if (SUCCEEDED(m_gameInput->GetCurrentReading(GameInputKindControllerButton, entry.device, &reading))) {
            const uint32_t buttonCount = reading->GetControllerButtonCount();
            if (buttonCount > 0) {
                outButtons.resize(buttonCount);
                reading->GetControllerButtonState(buttonCount, reinterpret_cast<bool*>(outButtons.data()));
                reading->Release();
                return true;
            }
            reading->Release();
        }
    }
    return false;
}

bool GameInputHelper::GetMotionState(const GUID& containerId, GameInputSensorsState& outState) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;

        IGameInputReading* reading = nullptr;
        if (SUCCEEDED(m_gameInput->GetCurrentReading(GameInputKindSensors, entry.device, &reading))) {
            const bool ok = reading->GetSensorsState(&outState);
            reading->Release();
            return ok;
        }
    }
    return false;
}

bool GameInputHelper::GetGamepadAxisMapping(const GUID& containerId, GameInputGamepadAxes axis, uint32_t& outIndex) {
    using Target = ControllerAxisBinding::Target;
    Target target;
    switch (axis) {
        case GameInputGamepadLeftThumbstickX:  target = Target::LeftStickX; break;
        case GameInputGamepadLeftThumbstickY:  target = Target::LeftStickY; break;
        case GameInputGamepadRightThumbstickX: target = Target::RightStickX; break;
        case GameInputGamepadRightThumbstickY: target = Target::RightStickY; break;
        case GameInputGamepadLeftTrigger:      target = Target::LeftTrigger; break;
        case GameInputGamepadRightTrigger:     target = Target::RightTrigger; break;
        default: return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;

        for (const auto& binding : entry.axisBindings) {
            if (binding.target == target && binding.elementKind == GameInputElementKindAxis) {
                outIndex = binding.index;
                return true;
            }
        }
        return false;
    }
    return false;
}

bool GameInputHelper::GetGamepadButtonMapping(const GUID& containerId, GameInputGamepadButtons button, uint32_t& outIndex) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_gameInput) return false;
    for (auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;

        IGameInputMapper* mapper = nullptr;
        if (SUCCEEDED(entry.device->CreateInputMapper(&mapper))) {
            GameInputButtonMapping mapping = {};
            bool ok = false;
            if (mapper->GetGamepadButtonMappingInfo(button, &mapping) && mapping.controllerElementKind == GameInputElementKindButton) {
                outIndex = mapping.controllerIndex;
                ok = true;
            }
            mapper->Release();
            return ok;
        }
    }
    return false;
}

bool GameInputHelper::RegisterReadingCallback(
    const GUID& containerId,
    GameInputKind inputKind,
    GameInputReadingCallback callback,
    void* context,
    GameInputCallbackToken* outToken,
    uint64_t expectedRuntimeGeneration,
    bool* temporarilyUnavailable) {
    if (temporarilyUnavailable) *temporarilyUnavailable = false;
    if (!outToken) return false;
    *outToken = 0;
    std::shared_lock callbackLock(m_callbackLifecycleMutex, std::try_to_lock);
    if (!callbackLock.owns_lock()) {
        if (temporarilyUnavailable) *temporarilyUnavailable = true;
        return false;
    }

    IGameInput* gameInput = nullptr;
    IGameInputDevice* targetDevice = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_gameInput || expectedRuntimeGeneration != m_runtimeGeneration) {
            if (temporarilyUnavailable) *temporarilyUnavailable = true;
            return false;
        }
        for (auto& entry : m_devices) {
            if (entry.containerId == containerId) {
                targetDevice = entry.device;
                break;
            }
        }

        if (!targetDevice) {
            if (temporarilyUnavailable) *temporarilyUnavailable = true;
            return false;
        }
        // 注册期间保持实例与目标设备存活；调用本身放到锁外，避免回调同步触发时死锁。
        gameInput = m_gameInput;
        gameInput->AddRef();
        targetDevice->AddRef();
    }

    const HRESULT hr = gameInput->RegisterReadingCallback(targetDevice, inputKind, context, callback, outToken);
    if (SUCCEEDED(hr)) {
        std::lock_guard lock(m_mutex);
        m_readingTokens.push_back(*outToken);
    }
    targetDevice->Release();
    gameInput->Release();
    if (FAILED(hr)) {
        char buf[128];
        snprintf(buf, sizeof(buf), "[GameInput] RegisterReadingCallback failed: HRESULT=0x%08X", static_cast<unsigned>(hr));
        LogToFrontend(buf, "warn");
        return false;
    }

    LogToFrontend("[GameInput] Reading callback registered successfully", "debug");
    return true;
}

void GameInputHelper::UnregisterReadingCallback(
    GameInputCallbackToken token,
    uint64_t expectedRuntimeGeneration) {
    if (token == 0) return;
    // 生命周期屏障保证旧上下文销毁前已完成注销；不等待运行库的慢速 Release。
    std::shared_lock callbackLock(m_callbackLifecycleMutex);

    IGameInput* gameInput = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_gameInput || expectedRuntimeGeneration != m_runtimeGeneration) {
            LogToFrontend("[GameInput] Skipped stale reading callback unregister.", "debug");
            return;
        }
        // 注销会等待正在执行的回调，必须先加引用并在锁外调用。
        gameInput = m_gameInput;
        gameInput->AddRef();
        std::erase(m_readingTokens, token);
    }
    const bool unregistered = gameInput->UnregisterCallback(token);
    gameInput->Release();
    LogToFrontend(unregistered ? "[GameInput] Reading callback unregistered" :
        "[GameInput] Reading callback unregister failed.", unregistered ? "debug" : "error");
}

void GameInputHelper::StopAll() {
    std::lock_guard<std::mutex> lock(m_mutex);
    StopAllLocked();
}

void GameInputHelper::StopAllLocked() {
    GameInputRumbleParams zero = {};
    for (auto& entry : m_devices) {
        if (entry.device && entry.rumbleSubmitted) {
            entry.device->SetRumbleState(&zero);
            entry.rumbleSubmitted = false;
        }
    }
}

std::map<GUID, int> GameInputHelper::GetContainerToXInputMap() {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::map<GUID, int> result;
    for (auto& entry : m_devices) {
        const GameInputDeviceInfo* info = nullptr;
        if (SUCCEEDED(entry.device->GetDeviceInfo(&info))) {
            (void)info;
        }
    }
    return result;
}

void CALLBACK GameInputHelper::OnDeviceStatusChanged(
    _In_ GameInputCallbackToken /*callbackToken*/,
    _In_ void* context,
    _In_ IGameInputDevice* device,
    _In_ uint64_t /*timestamp*/,
    _In_ GameInputDeviceStatus currentStatus,
    _In_ GameInputDeviceStatus previousStatus) {
    auto* self = static_cast<GameInputHelper*>(context);
    std::lock_guard<std::mutex> lock(self->m_mutex);
    if (!self->m_acceptDeviceCallbacks) return;

    if (currentStatus & GameInputDeviceConnected) {
        const GameInputDeviceInfo* info = nullptr;
        const HRESULT infoResult = device->GetDeviceInfo(&info);
        if (FAILED(infoResult) || !info) {
            char message[160];
            snprintf(message, sizeof(message),
                "[GameInput][Recognition] GetDeviceInfo failed: HRESULT=0x%08X, nullInfo=%d",
                static_cast<unsigned>(infoResult), info == nullptr);
            LogToFrontend(message, "warn");
            return;
        }

        device->AddRef();
        DeviceEntry entry;
        entry.generation = ++self->m_nextDeviceGeneration;
        entry.device = device;
        entry.containerId = info->containerId;
        entry.vendorId = info->vendorId;
        entry.productId = info->productId;
        entry.supportedInput = info->supportedInput;
        entry.supportedRumbleMotors = info->supportedRumbleMotors;

        if (info->controllerInfo) {
            const uint32_t axisCount = info->controllerInfo->controllerAxisCount;
            const uint32_t buttonCount = info->controllerInfo->controllerButtonCount;
            const uint32_t switchCount = info->controllerInfo->controllerSwitchCount;

            if (axisCount > 0 && info->controllerInfo->controllerAxisLabels) {
                entry.controllerAxisLabels.assign(
                    info->controllerInfo->controllerAxisLabels,
                    info->controllerInfo->controllerAxisLabels + axisCount);
            }
            if (buttonCount > 0 && info->controllerInfo->controllerButtonLabels) {
                entry.controllerButtonLabels.assign(
                    info->controllerInfo->controllerButtonLabels,
                    info->controllerInfo->controllerButtonLabels + buttonCount);
            }
            if (switchCount > 0 && info->controllerInfo->controllerSwitchInfo) {
                entry.controllerSwitchInfo.assign(
                    info->controllerInfo->controllerSwitchInfo,
                    info->controllerInfo->controllerSwitchInfo + switchCount);
            }

            for (uint32_t i = 0; i < axisCount && i < 127 && i < entry.controllerAxisLabels.size(); ++i) {
                if (entry.controllerAxisLabels[i] == GameInputLabelXboxLeftTrigger) {
                    entry.ltAxisIndex = static_cast<int8_t>(i);
                } else if (entry.controllerAxisLabels[i] == GameInputLabelXboxRightTrigger) {
                    entry.rtAxisIndex = static_cast<int8_t>(i);
                }
            }
        }

        IGameInputMapper* mapper = nullptr;
        if (SUCCEEDED(device->CreateInputMapper(&mapper))) {
            using AxisTarget = ControllerAxisBinding::Target;
            const std::array<std::pair<GameInputGamepadAxes, AxisTarget>, 6> axisSemantics = {{
                { GameInputGamepadLeftThumbstickX, AxisTarget::LeftStickX },
                { GameInputGamepadLeftThumbstickY, AxisTarget::LeftStickY },
                { GameInputGamepadRightThumbstickX, AxisTarget::RightStickX },
                { GameInputGamepadRightThumbstickY, AxisTarget::RightStickY },
                { GameInputGamepadLeftTrigger, AxisTarget::LeftTrigger },
                { GameInputGamepadRightTrigger, AxisTarget::RightTrigger },
            }};

            for (const auto& [semantic, target] : axisSemantics) {
                GameInputAxisMapping mapping = {};
                if (!mapper->GetGamepadAxisMappingInfo(semantic, &mapping)) {
                    continue;
                }

                ControllerAxisBinding binding;
                binding.elementKind = mapping.controllerElementKind;
                binding.index = mapping.controllerIndex;
                binding.isInverted = mapping.isInverted;
                binding.fromTwoButtons = mapping.fromTwoButtons;
                binding.buttonMinIndexValue = mapping.buttonMinIndexValue;
                binding.referenceDirection = mapping.referenceDirection;
                binding.target = target;
                entry.axisBindings.push_back(binding);
            }

            const std::array<std::pair<GameInputGamepadButtons, uint32_t>, 14> buttonSemantics = {{
                { GameInputGamepadA, CM_BTN_A },
                { GameInputGamepadB, CM_BTN_B },
                { GameInputGamepadX, CM_BTN_X },
                { GameInputGamepadY, CM_BTN_Y },
                { GameInputGamepadLeftShoulder, CM_BTN_LB },
                { GameInputGamepadRightShoulder, CM_BTN_RB },
                { GameInputGamepadLeftThumbstick, CM_BTN_L3 },
                { GameInputGamepadRightThumbstick, CM_BTN_R3 },
                { GameInputGamepadMenu, CM_BTN_START },
                { GameInputGamepadView, CM_BTN_BACK },
                { GameInputGamepadDPadUp, CM_BTN_UP },
                { GameInputGamepadDPadDown, CM_BTN_DOWN },
                { GameInputGamepadDPadLeft, CM_BTN_LEFT },
                { GameInputGamepadDPadRight, CM_BTN_RIGHT },
            }};

            for (const auto& [semantic, cmMask] : buttonSemantics) {
                GameInputButtonMapping mapping = {};
                if (!mapper->GetGamepadButtonMappingInfo(semantic, &mapping)) {
                    continue;
                }

                ControllerButtonBinding binding;
                binding.elementKind = mapping.controllerElementKind;
                binding.index = mapping.controllerIndex;
                binding.isInverted = mapping.isInverted;
                binding.switchPosition = mapping.switchPosition;
                binding.cmMask = cmMask;
                entry.buttonBindings.push_back(binding);
            }

            mapper->Release();
        }

        self->m_devices.push_back(entry);
        // 异步枚举补全后，前端需要重新计算设备能力；由监控线程检测该代次并刷新设备列表。
        ++self->m_deviceSetGeneration;

        char buf[512];
        snprintf(
            buf,
            sizeof(buf),
            "[GameInput][Recognition] Device connected: VID=%04X, PID=%04X, container=%s, status=0x%X->0x%X, supportedInput=0x%X, rumble=0x%X, LTaxis=%d, RTaxis=%d, axisBindings=%zu, buttonBindings=%zu",
            info->vendorId,
            info->productId,
            GuidToCompactString(info->containerId).c_str(),
            static_cast<unsigned>(previousStatus),
            static_cast<unsigned>(currentStatus),
            static_cast<unsigned>(info->supportedInput),
            static_cast<unsigned>(info->supportedRumbleMotors),
            entry.ltAxisIndex,
            entry.rtAxisIndex,
            entry.axisBindings.size(),
            entry.buttonBindings.size());
        LogToFrontend(buf, "debug");
        snprintf(buf, sizeof(buf),
            "[GameInput][Identity] generation=%llu, family=%d, pnpPath=\"%s\"",
            static_cast<unsigned long long>(entry.generation), static_cast<int>(info->deviceFamily),
            info->pnpPath ? info->pnpPath : "");
        LogToFrontend(buf, "debug");
        return;
    }

    for (const auto& entry : self->m_devices) {
        if (entry.device != device) continue;
        char buf[320];
        snprintf(buf, sizeof(buf),
                 "[GameInput][Binding] Device disconnected: VID=%04X, PID=%04X, container=%s, status=0x%X->0x%X",
                 entry.vendorId, entry.productId, GuidToCompactString(entry.containerId).c_str(),
                 static_cast<unsigned>(previousStatus), static_cast<unsigned>(currentStatus));
        LogToFrontend(buf, "warn");
        break;
    }

    const size_t beforeRemove = self->m_devices.size();
    auto it = std::remove_if(self->m_devices.begin(), self->m_devices.end(), [&](const DeviceEntry& entry) {
        if (entry.device == device) {
            entry.device->Release();
            return true;
        }
        return false;
    });
    self->m_devices.erase(it, self->m_devices.end());
    if (self->m_devices.size() != beforeRemove) {
        ++self->m_deviceSetGeneration;
    }
}

bool GameInputHelper::GetLabels(const GUID& containerId, GameInputLabels& out) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& entry : m_devices) {
        if (entry.containerId != containerId) continue;

        out.supportedInput = entry.supportedInput;
        out.axisLabels = entry.controllerAxisLabels;
        out.buttonLabels = entry.controllerButtonLabels;
        return true;
    }
    return false;
}
