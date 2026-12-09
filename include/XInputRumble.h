#pragma once
#include <Windows.h>
#include <cstdint>
#include <functional>

// 动态加载 XInput 用于震动控制与独立扳机读取
class XInputRumble {
public:
    XInputRumble();
    ~XInputRumble();

    bool IsAvailable() const { return m_available; }

    // 为指定用户槽位设置震动（默认索引 0）
    bool SetVibration(uint16_t leftMotor, uint16_t rightMotor, DWORD userIndex = 0);
    void StopAll();

    // 通过 XInput 读取独立 LT/RT 扳机值（范围 0-255），成功返回 true 并填充输出参数
    bool GetTriggers(uint8_t& outLT, uint8_t& outRT, DWORD userIndex = 0);

private:
    // 镜像 XInput 结构体以避免引入头文件依赖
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

    typedef DWORD(WINAPI* XInputSetState_t)(DWORD dwUserIndex, XINPUT_VIBRATION_T* pVibration);
    typedef DWORD(WINAPI* XInputGetState_t)(DWORD dwUserIndex, XINPUT_STATE_T* pState);
    
    HMODULE m_hXInput = nullptr;
    XInputSetState_t m_pXInputSetState = nullptr;
    XInputGetState_t m_pXInputGetState = nullptr;
    bool m_available = false;
};
