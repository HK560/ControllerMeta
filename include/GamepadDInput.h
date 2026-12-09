#pragma once
#define NOMINMAX
#define DIRECTINPUT_VERSION 0x0800
#include <Windows.h>
#include <dinput.h>
#include <string>
#include <vector>
#include <mutex>
#include "IGamepad.h"

// Forward declaration
class GamepadDInput : public IGamepad {
public:
    GamepadDInput(LPDIRECTINPUTDEVICE8 device, const DIDEVICEINSTANCEW& instance);
    virtual ~GamepadDInput();

    // Poll current state
    void Update();

    // IGamepad Interface
    std::string GetName() const override;
    GamepadProtocol GetProtocol() const override { return GamepadProtocol::DirectInput; }
    std::string GetDevicePath() const override; 
    int GetPlayerIndex() const override { return -1; } 
    std::string GetStateJSON() override;
    std::string GetDeviceInfoJSON() const override;
    void SetVibration(float leftMotor, float rightMotor) override;
    bool IsConnected() const override;

    uint16_t GetVendorId() const override { return m_vendorId; }
    uint16_t GetProductId() const override { return m_productId; }

    // Access to internal
    GUID GetInstanceGuid() const { return m_instanceGuid; }

private:
    LPDIRECTINPUTDEVICE8 m_device = nullptr;
    GUID m_instanceGuid;
    GUID m_productGuid;
    std::wstring m_productName;
    std::wstring m_instanceName;

    DIJOYSTATE2 m_lastState = {};
    bool m_isConnected = false;
    uint16_t m_vendorId = 0;
    uint16_t m_productId = 0;
};
