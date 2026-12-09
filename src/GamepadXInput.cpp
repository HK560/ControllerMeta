#include "GamepadXInput.h"
#include "GamepadButtons.h"
#include <Xinput.h>
#include <cmath>
#include <algorithm>
#include <mutex>
#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"
#include "Logger.h"

using namespace rapidjson;

// 静态 XInput API 函数指针
static HMODULE s_hXInput = nullptr;
static XInputSetState_t s_pXInputSetState = nullptr;
static XInputGetState_t s_pXInputGetState = nullptr;
static XInputGetStateEx_t s_pXInputGetStateEx = nullptr;
static XInputGetCapabilities_t s_pXInputGetCapabilities = nullptr;
static bool s_xInputLoadFailureLogged = false;
static std::mutex s_xInputApiMutex;

namespace {

constexpr WORD kXInputGuideButtonMask = 0x0400;

} // namespace

namespace {

float NormalizeStickValue(SHORT val) {
    return std::clamp(val / 32767.0f, -1.0f, 1.0f);
}

uint32_t TranslateButtons(WORD buttons) {
    uint32_t cmButtons = 0;
    if (buttons & XINPUT_GAMEPAD_DPAD_UP) cmButtons |= CM_BTN_UP;
    if (buttons & XINPUT_GAMEPAD_DPAD_DOWN) cmButtons |= CM_BTN_DOWN;
    if (buttons & XINPUT_GAMEPAD_DPAD_LEFT) cmButtons |= CM_BTN_LEFT;
    if (buttons & XINPUT_GAMEPAD_DPAD_RIGHT) cmButtons |= CM_BTN_RIGHT;
    if (buttons & XINPUT_GAMEPAD_START) cmButtons |= CM_BTN_START;
    if (buttons & XINPUT_GAMEPAD_BACK) cmButtons |= CM_BTN_BACK;
    if (buttons & XINPUT_GAMEPAD_LEFT_THUMB) cmButtons |= CM_BTN_L3;
    if (buttons & XINPUT_GAMEPAD_RIGHT_THUMB) cmButtons |= CM_BTN_R3;
    if (buttons & XINPUT_GAMEPAD_LEFT_SHOULDER) cmButtons |= CM_BTN_LB;
    if (buttons & XINPUT_GAMEPAD_RIGHT_SHOULDER) cmButtons |= CM_BTN_RB;
    if (buttons & kXInputGuideButtonMask) cmButtons |= CM_BTN_GUIDE;
    if (buttons & XINPUT_GAMEPAD_A) cmButtons |= CM_BTN_A;
    if (buttons & XINPUT_GAMEPAD_B) cmButtons |= CM_BTN_B;
    if (buttons & XINPUT_GAMEPAD_X) cmButtons |= CM_BTN_X;
    if (buttons & XINPUT_GAMEPAD_Y) cmButtons |= CM_BTN_Y;
    return cmButtons;
}

} // namespace

#pragma comment(lib, "setupapi.lib")

bool GamepadXInput::InitializeAPI() {
    std::lock_guard<std::mutex> lock(s_xInputApiMutex);
    if (s_hXInput) return s_pXInputGetState != nullptr;

    // 按照优先级顺序尝试加载 XInput DLL
    const wchar_t* dllNames[] = {
        L"xinput1_4.dll",
        L"xinput1_3.dll", 
        L"xinput9_1_0.dll",
    };

    const wchar_t* loadedDll = nullptr;
    for (const auto& dll : dllNames) {
        s_hXInput = LoadLibraryW(dll);
        if (s_hXInput) {
            loadedDll = dll;
            break;
        }
    }

    if (s_hXInput) {
        s_pXInputSetState = (XInputSetState_t)GetProcAddress(s_hXInput, "XInputSetState");
        s_pXInputGetState = (XInputGetState_t)GetProcAddress(s_hXInput, "XInputGetState");
        s_pXInputGetCapabilities = (XInputGetCapabilities_t)GetProcAddress(s_hXInput, "XInputGetCapabilities");

        // 尝试加载未公开的 XInputGetStateEx（序号 100）以支持 Guide 按钮
        s_pXInputGetStateEx = (XInputGetStateEx_t)GetProcAddress(s_hXInput, (LPCSTR)100);
        if (s_pXInputGetStateEx) {
            LogToFrontend("[XInput] XInputGetStateEx (ordinal 100) loaded - Guide button supported", "info");
        }

        char dllName[64] = {};
        WideCharToMultiByte(CP_UTF8, 0, loadedDll, -1, dllName, sizeof(dllName), nullptr, nullptr);
        char logBuf[256];
        snprintf(logBuf, sizeof(logBuf),
                 "[XInput][Scan] API loaded: dll=%s, getState=%s, setState=%s, capabilities=%s, guideButton=%s",
                 dllName,
                 s_pXInputGetState ? "yes" : "no",
                 s_pXInputSetState ? "yes" : "no",
                 s_pXInputGetCapabilities ? "yes" : "no",
                 s_pXInputGetStateEx ? "yes" : "no");
        LogToFrontend(logBuf, s_pXInputGetState ? "info" : "error");
    } else if (!s_xInputLoadFailureLogged) {
        LogToFrontend("[XInput][Scan] No supported XInput DLL could be loaded (tried xinput1_4, xinput1_3, xinput9_1_0).", "warn");
        s_xInputLoadFailureLogged = true;
    }

    return (s_hXInput != nullptr && s_pXInputGetState != nullptr);
}

void GamepadXInput::ShutdownAPI() {
    std::lock_guard<std::mutex> lock(s_xInputApiMutex);
    if (s_hXInput) {
        FreeLibrary(s_hXInput);
        s_hXInput = nullptr;
        s_pXInputSetState = nullptr;
        s_pXInputGetState = nullptr;
        s_pXInputGetStateEx = nullptr;
        s_pXInputGetCapabilities = nullptr;
    }
}

bool GamepadXInput::CheckConnection(DWORD userIndex) {
    if (!s_pXInputGetState) return false;
    XINPUT_STATE_T state = {};
    return (GetState(userIndex, &state) == ERROR_SUCCESS);
}

GamepadXInput::GamepadXInput(DWORD userIndex) : m_userIndex(userIndex) {
    InitializeAPI();
    
    if (s_pXInputGetCapabilities) {
        XINPUT_CAPABILITIES_T caps = {};
        
        const DWORD result = s_pXInputGetCapabilities(m_userIndex, 0, &caps);
        if (result == ERROR_SUCCESS) {
            char buf[512];
            snprintf(buf, sizeof(buf), "[XInput] Device Connected: UserIndex=%lu, Type=%u, SubType=%u, Flags=0x%04X", 
                     m_userIndex, caps.Type, caps.SubType, caps.Flags);
            LogToFrontend(buf);
            
            snprintf(buf, sizeof(buf), "[XInput] Caps: Buttons=0x%04X, LT=%u, RT=%u, LX=%d, LY=%d, RX=%d, RY=%d",
                     caps.Gamepad.wButtons, caps.Gamepad.bLeftTrigger, caps.Gamepad.bRightTrigger,
                     caps.Gamepad.sThumbLX, caps.Gamepad.sThumbLY, caps.Gamepad.sThumbRX, caps.Gamepad.sThumbRY);
            LogToFrontend(buf);
        } else {
            char buf[192];
            snprintf(buf, sizeof(buf), "[XInput][Recognition] GetCapabilities failed: slot=%lu, error=%lu",
                     m_userIndex, result);
            LogToFrontend(buf, "warn");
        }
    }

}

GamepadXInput::~GamepadXInput() {
    // 不在此处卸载 DLL，避免影响其他仍在使用 XInput 的实例
}

std::string GamepadXInput::GetName() const {
    return "Xbox Controller (XInput)";
}

std::string GamepadXInput::GetDevicePath() const {
    return std::string("XInput\\User") + std::to_string(m_userIndex);
}

bool GamepadXInput::IsConnected() const {
    XINPUT_STATE_T state = {};
    return (GetState(m_userIndex, &state) == ERROR_SUCCESS);
}

void GamepadXInput::SetVibration(float leftMotor, float rightMotor) {
    if (!s_pXInputSetState) return;

    XINPUT_VIBRATION_T vib;
    vib.wLeftMotorSpeed = static_cast<WORD>(leftMotor * 65535.0f);
    vib.wRightMotorSpeed = static_cast<WORD>(rightMotor * 65535.0f);
    s_pXInputSetState(m_userIndex, &vib);
}

DWORD GamepadXInput::SetState(DWORD userIndex, XINPUT_VIBRATION_T* pVib) {
    if (s_pXInputSetState) {
        return s_pXInputSetState(userIndex, pVib);
    }
    return ERROR_NOT_SUPPORTED;
}

DWORD GamepadXInput::GetState(DWORD userIndex, XINPUT_STATE_T* pState) {
    if (!pState) return ERROR_INVALID_PARAMETER;
    if (!s_pXInputGetState) return ERROR_NOT_SUPPORTED;

    if (s_pXInputGetStateEx) {
        return s_pXInputGetStateEx(userIndex, pState);
    }
    return s_pXInputGetState(userIndex, pState);
}

GamepadXInput::NormalizedState GamepadXInput::NormalizeState(const XINPUT_STATE_T& state) {
    NormalizedState normalized;
    normalized.lx = NormalizeStickValue(state.Gamepad.sThumbLX);
    // 与 HID / GameInput 的摇杆坐标约定保持一致
    normalized.ly = NormalizeStickValue(state.Gamepad.sThumbLY);
    normalized.rx = NormalizeStickValue(state.Gamepad.sThumbRX);
    normalized.ry = NormalizeStickValue(state.Gamepad.sThumbRY);
    normalized.triggerL = state.Gamepad.bLeftTrigger;
    normalized.triggerR = state.Gamepad.bRightTrigger;
    normalized.buttons = TranslateButtons(state.Gamepad.wButtons);
    return normalized;
}

std::string GamepadXInput::GetDeviceInfoJSON() const {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("vid", 1118, a);
    d.AddMember("pid", 654, a);
    d.AddMember("productName", "Xbox Controller (XInput)", a);
    d.AddMember("manufacturer", "Microsoft Corporation", a);
    d.AddMember("version", 0, a);
    d.AddMember("protocol", "XInput", a);

    Value xi(kObjectType);
    xi.AddMember("userIndex", (int)m_userIndex, a);

    if (s_pXInputGetCapabilities) {
        XINPUT_CAPABILITIES_T caps = {};
        if (s_pXInputGetCapabilities(m_userIndex, 0, &caps) == ERROR_SUCCESS) {
            xi.AddMember("type",        (int)caps.Type,    a);
            xi.AddMember("subType",     (int)caps.SubType, a);
            xi.AddMember("flags",       (int)caps.Flags,   a);
            xi.AddMember("caps_buttons",(int)caps.Gamepad.wButtons, a);
            xi.AddMember("caps_vibration",
                caps.Vibration.wLeftMotorSpeed > 0 || caps.Vibration.wRightMotorSpeed > 0, a);
        }
    }

    d.AddMember("xinputInfo", xi, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

std::string GamepadXInput::GetStateJSON() {
    if (!s_pXInputGetState) return "";

    XINPUT_STATE_T state = {};
    const DWORD result = GetState(m_userIndex, &state);

    if (result != ERROR_SUCCESS) {
        m_isConnected = false;
        return "";
    }

    m_isConnected = true;
    m_lastState = state;
    const NormalizedState normalized = NormalizeState(state);

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type",       "gamepad_data",            a);
    d.AddMember("deviceName", "Xbox Controller (XInput)", a);
    d.AddMember("protocol",   "XInput",                  a);
    d.AddMember("port",       (int)m_userIndex,          a);
    d.AddMember("buttons",    (uint64_t)normalized.buttons, a);

    Value ls(kArrayType);
    Value lp(kObjectType);
    lp.AddMember("x", normalized.lx, a);
    lp.AddMember("y", normalized.ly, a);
    lp.AddMember("t", 0, a);
    lp.AddMember("rawX", (int)state.Gamepad.sThumbLX, a);
    lp.AddMember("rawY", (int)state.Gamepad.sThumbLY, a);
    ls.PushBack(lp, a);
    d.AddMember("leftStick", ls, a);

    Value rs(kArrayType);
    Value rp(kObjectType);
    rp.AddMember("x", normalized.rx, a);
    rp.AddMember("y", normalized.ry, a);
    rp.AddMember("t", 0, a);
    rp.AddMember("rawX", (int)state.Gamepad.sThumbRX, a);
    rp.AddMember("rawY", (int)state.Gamepad.sThumbRY, a);
    rs.PushBack(rp, a);
    d.AddMember("rightStick", rs, a);

    d.AddMember("triggerL", (int)normalized.triggerL,  a);
    d.AddMember("triggerR", (int)normalized.triggerR, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}
