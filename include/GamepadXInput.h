#pragma once
#define NOMINMAX
#include <Windows.h>
#include <cstdint>
#include <string>
#include "IGamepad.h"

// 镜像 XInput 类型与函数指针，避免强依赖特定 SDK 头文件版本
typedef struct {
    WORD wLeftMotorSpeed;
    WORD wRightMotorSpeed;
} XINPUT_VIBRATION_T;

typedef struct {
    WORD wButtons;
    BYTE bLeftTrigger;
    BYTE bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
} XINPUT_GAMEPAD_T;

typedef struct {
    DWORD dwPacketNumber;
    XINPUT_GAMEPAD_T Gamepad;
} XINPUT_STATE_T;

typedef struct {
    BYTE Type;
    BYTE SubType;
    WORD Flags;
    XINPUT_GAMEPAD_T Gamepad;
    XINPUT_VIBRATION_T Vibration;
} XINPUT_CAPABILITIES_T;

typedef DWORD(WINAPI* XInputSetState_t)(DWORD dwUserIndex, XINPUT_VIBRATION_T* pVibration);
typedef DWORD(WINAPI* XInputGetState_t)(DWORD dwUserIndex, XINPUT_STATE_T* pState);
typedef DWORD(WINAPI* XInputGetCapabilities_t)(DWORD dwUserIndex, DWORD dwFlags, XINPUT_CAPABILITIES_T* pCapabilities);

// 未公开的 XInputGetStateEx（序号 100），用于支持读取 Guide 按钮
typedef DWORD(WINAPI* XInputGetStateEx_t)(DWORD dwUserIndex, XINPUT_STATE_T* pState);

class GamepadXInput : public IGamepad {
public:
    struct NormalizedState {
        float lx = 0.0f;
        float ly = 0.0f;
        float rx = 0.0f;
        float ry = 0.0f;
        BYTE triggerL = 0;
        BYTE triggerR = 0;
        uint32_t buttons = 0;
    };

    GamepadXInput(DWORD userIndex);
    virtual ~GamepadXInput();

    static bool InitializeAPI();
    static void ShutdownAPI();
    
    static DWORD SetState(DWORD userIndex, XINPUT_VIBRATION_T* pVibration);

    // 读取 XInput 当前状态（扳机、摇杆、按钮）的静态辅助函数
    static DWORD GetState(DWORD userIndex, XINPUT_STATE_T* pState);

    // 供手柄对象与数据提供者共享的状态标准化辅助函数
    static NormalizedState NormalizeState(const XINPUT_STATE_T& state);

    static bool CheckConnection(DWORD userIndex);

    // IGamepad 接口实现
    std::string GetDeviceInfoJSON() const override;
    std::string GetName() const override;
    std::string GetLayoutType() const override { return "xbox"; }
    GamepadProtocol GetProtocol() const override { return GamepadProtocol::XInput; }
    std::string GetDevicePath() const override;
    int GetPlayerIndex() const override { return (int)m_userIndex; } 
    std::string GetStateJSON() override;
    void SetVibration(float leftMotor, float rightMotor) override;
    bool IsConnected() const override;

    int GetXInputIndex() const override { return (int)m_userIndex; }
    bool SupportsXInput() const override { return true; }
    uint64_t GetSteamInputHandle() const override { return m_steamInputHandle; }
    void SetSteamInputHandle(uint64_t handle) override { m_steamInputHandle = handle; }

    uint16_t GetVendorId() const override { return 0x045E; }
    uint16_t GetProductId() const override { return 0x028E; }

private:
    DWORD m_userIndex;
    XINPUT_STATE_T m_lastState = {};
    bool m_isConnected = false;
    uint64_t m_steamInputHandle = 0;

    uint64_t m_lastPollTime = 0;
};
