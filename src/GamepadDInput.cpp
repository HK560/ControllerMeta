#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include "GamepadDInput.h"
#include <sstream>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <codecvt>
#include <locale>
#include "Logger.h"

GamepadDInput::GamepadDInput(LPDIRECTINPUTDEVICE8 device, const DIDEVICEINSTANCEW& instance) {
    m_device = device;
    m_device->AddRef();
    m_instanceGuid = instance.guidInstance;
    m_productGuid = instance.guidProduct;
    m_productName = instance.tszProductName;
    m_instanceName = instance.tszInstanceName;

    // 产品 GUID 格式：[PID][VID][0000][0000-0000-0000-0000]，Data1 低字为 VID，高字为 PID
    m_vendorId = LOWORD(m_productGuid.Data1);
    m_productId = HIWORD(m_productGuid.Data1);

    char buf[512];
    std::string name = GetName();
    snprintf(buf, sizeof(buf), "[DirectInput][Recognition] Device created: name=\"%s\", VID=0x%04X, PID=0x%04X", name.c_str(), m_vendorId, m_productId);
    LogToFrontend(buf);

    DIDEVCAPS caps = {};
    caps.dwSize = sizeof(DIDEVCAPS);
    if (SUCCEEDED(m_device->GetCapabilities(&caps))) {
        snprintf(buf, sizeof(buf), "[DirectInput] Caps: Buttons=%lu, Axes=%lu, POVs=%lu, Flags=0x%08lX", 
                 caps.dwButtons, caps.dwAxes, caps.dwPOVs, caps.dwFlags);
        LogToFrontend(buf);
    }

    const HRESULT dataFormatResult = m_device->SetDataFormat(&c_dfDIJoystick2);
    if (FAILED(dataFormatResult)) {
        snprintf(buf, sizeof(buf), "[DirectInput][Handshake] SetDataFormat failed: HRESULT=0x%08lX",
                 static_cast<unsigned long>(dataFormatResult));
        LogToFrontend(buf, "error");
    } else {
        LogToFrontend("[DirectInput][Handshake] DIJOYSTATE2 data format configured.", "debug");
    }

    // 协作级别（SetCooperativeLevel）依赖窗口句柄，由 GamepadManager 统一配置
    const HRESULT acquireResult = m_device->Acquire();
    if (FAILED(acquireResult)) {
        snprintf(buf, sizeof(buf), "[DirectInput][Handshake] Initial Acquire failed: HRESULT=0x%08lX",
                 static_cast<unsigned long>(acquireResult));
        LogToFrontend(buf, "warn");
    }

    // 设置轴范围为 -32768 到 32767
    DIPROPRANGE diprg; 
    diprg.diph.dwSize       = sizeof(DIPROPRANGE); 
    diprg.diph.dwHeaderSize = sizeof(DIPROPHEADER); 
    diprg.diph.dwHow        = DIPH_DEVICE; 
    diprg.diph.dwObj        = 0; 
    diprg.lMin              = -32768; 
    diprg.lMax              = 32767; 
    
    const HRESULT rangeResult = m_device->SetProperty(DIPROP_RANGE, &diprg.diph);
    if (FAILED(rangeResult)) {
        snprintf(buf, sizeof(buf), "[DirectInput][Handshake] Axis range configuration failed: HRESULT=0x%08lX",
                 static_cast<unsigned long>(rangeResult));
        LogToFrontend(buf, "warn");
    }

    snprintf(buf, sizeof(buf),
             "[DirectInput][Handshake] Initialization completed: dataFormat=%s, acquire=%s, axisRange=%s",
             SUCCEEDED(dataFormatResult) ? "ready" : "failed",
             SUCCEEDED(acquireResult) ? "ready" : "deferred",
             SUCCEEDED(rangeResult) ? "ready" : "default");
    LogToFrontend(buf, FAILED(dataFormatResult) ? "warn" : "info");
}

static float NormalizeAxis(LONG val) {
    return std::max(-1.0f, std::min(1.0f, val / 32767.0f));
}

GamepadDInput::~GamepadDInput() {
    if (m_device) {
        m_device->Unacquire();
        m_device->Release();
        m_device = nullptr;
    }
}

std::string GamepadDInput::GetName() const {
    return std::wstring_convert<std::codecvt_utf8<wchar_t>>().to_bytes(m_productName);
}

std::string GamepadDInput::GetDevicePath() const {
    LPOLESTR guidStr;
    if (SUCCEEDED(StringFromCLSID(m_instanceGuid, &guidStr))) {
        std::wstring ws(guidStr);
        CoTaskMemFree(guidStr);
        return std::wstring_convert<std::codecvt_utf8<wchar_t>>().to_bytes(ws);
    }
    return "DInput Device";
}

bool GamepadDInput::IsConnected() const {
    // 在没有轮询失败的情况下，DInput 设备不会主动通知断开连接
    return m_isConnected;
}

void GamepadDInput::Update() {
    if (!m_device) return;

    HRESULT hr = m_device->Poll();
    if (FAILED(hr)) {
        hr = m_device->Acquire();
        while (hr == DIERR_INPUTLOST) {
            hr = m_device->Acquire();
        }
    }

    if (FAILED(hr)) {
        m_isConnected = false;
        return;
    }

    hr = m_device->GetDeviceState(sizeof(DIJOYSTATE2), &m_lastState);
    if (FAILED(hr)) {
        m_isConnected = false;
        return;
    }

    m_isConnected = true;
}

void GamepadDInput::SetVibration(float leftMotor, float rightMotor) {
    // DInput 力反馈依赖复杂 Effects 接口，此处暂不实现
}

std::string GamepadDInput::GetDeviceInfoJSON() const {
    std::ostringstream json;
    json << "{";
    json << "\"vid\": " << m_vendorId << ",";
    json << "\"pid\": " << m_productId << ",";
    json << "\"productName\": \"" << GetName() << "\",";
    json << "\"manufacturer\": \"(Standard DInput)\",";
    json << "\"version\": 0,";
    json << "\"protocol\": \"DirectInput\",";
    
    // DirectInput 设备 GUID 信息
    json << "\"dinputInfo\": {";
    
    wchar_t guidStr[40];
    StringFromGUID2(m_instanceGuid, guidStr, 40);
    
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, guidStr, -1, NULL, 0, NULL, NULL);
    std::string strTo(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, guidStr, -1, &strTo[0], size_needed, NULL, NULL);
    if (!strTo.empty() && strTo.back() == 0) strTo.pop_back();

    json << "\"instanceGuid\": \"" << strTo << "\",";
    
    StringFromGUID2(m_productGuid, guidStr, 40);
    size_needed = WideCharToMultiByte(CP_UTF8, 0, guidStr, -1, NULL, 0, NULL, NULL);
    strTo.resize(size_needed);
    WideCharToMultiByte(CP_UTF8, 0, guidStr, -1, &strTo[0], size_needed, NULL, NULL);
    if (!strTo.empty() && strTo.back() == 0) strTo.pop_back();

    json << "\"productGuid\": \"" << strTo << "\"";
    json << "}";
    json << "}";
    return json.str();
}


std::string GamepadDInput::GetStateJSON() {
    Update();
    if (!m_isConnected) return "";

    std::ostringstream json;
    json << "{\"type\":\"gamepad_data\"";
    json << ",\"deviceName\":\"" << GetName() << "\"";
    json << ",\"protocol\":\"DirectInput\"";
    
    // DIJOYSTATE2 最多支持 128 个按钮，当前前端仅消费前 32 位按钮掩码
    uint32_t b = 0;
    for (int i = 0; i < 32; i++) {
        if (m_lastState.rgbButtons[i] & 0x80) b |= (1 << i);
    }
    json << ",\"buttons\":" << b;

    float lx = NormalizeAxis(m_lastState.lX);
    float ly = NormalizeAxis(m_lastState.lY);
    float rx = NormalizeAxis(m_lastState.lRx);
    float ry = NormalizeAxis(m_lastState.lRy);
    float z  = NormalizeAxis(m_lastState.lZ);
    float rz = NormalizeAxis(m_lastState.lRz);

    // DirectInput 轴映射随设备驱动差异较大，默认按常见布局映射到左右摇杆并透传 rawAxes
    json << ",\"leftStick\":[{\"x\":" << lx << ",\"y\":" << ly << ",\"t\":0}]";
    json << ",\"rightStick\":[{\"x\":" << rx << ",\"y\":" << ry << ",\"t\":0}]";

    json << ",\"rawAxes\":{" 
         << "\"x\":" << m_lastState.lX
         << ",\"y\":" << m_lastState.lY
         << ",\"z\":" << m_lastState.lZ
         << ",\"rx\":" << m_lastState.lRx
         << ",\"ry\":" << m_lastState.lRy
         << ",\"rz\":" << m_lastState.lRz
         << "}";

    json << "}";
    return json.str();
}
