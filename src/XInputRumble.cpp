#include "XInputRumble.h"

XInputRumble::XInputRumble() {
    // 按优先级尝试加载系统可用的 XInput DLL
    const wchar_t* dllNames[] = {
        L"xinput1_4.dll",
        L"xinput1_3.dll", 
        L"xinput9_1_0.dll",
    };

    for (const auto& dll : dllNames) {
        m_hXInput = LoadLibraryW(dll);
        if (m_hXInput) break;
    }

    if (m_hXInput) {
        m_pXInputSetState = (XInputSetState_t)GetProcAddress(m_hXInput, "XInputSetState");
        m_pXInputGetState = (XInputGetState_t)GetProcAddress(m_hXInput, "XInputGetState");
        m_available = (m_pXInputSetState != nullptr && m_pXInputGetState != nullptr);
    }
}

XInputRumble::~XInputRumble() {
    StopAll();
    if (m_hXInput) {
        FreeLibrary(m_hXInput);
        m_hXInput = nullptr;
    }
}

bool XInputRumble::SetVibration(uint16_t leftMotor, uint16_t rightMotor, DWORD userIndex) {
    if (!m_available) return false;

    XINPUT_VIBRATION_T vib;
    vib.wLeftMotorSpeed = leftMotor;
    vib.wRightMotorSpeed = rightMotor;

    DWORD result = m_pXInputSetState(userIndex, &vib);
    return (result == ERROR_SUCCESS);
}

void XInputRumble::StopAll() {
    if (!m_available) return;
    for (DWORD i = 0; i < 4; i++) {
        SetVibration(0, 0, i);
    }
}

bool XInputRumble::GetTriggers(uint8_t& outLT, uint8_t& outRT, DWORD userIndex) {
    if (!m_available || !m_pXInputGetState) return false;

    XINPUT_STATE_T state = {};
    DWORD result = m_pXInputGetState(userIndex, &state);
    if (result != ERROR_SUCCESS) return false;

    outLT = state.Gamepad.bLeftTrigger;
    outRT = state.Gamepad.bRightTrigger;
    return true;
}
