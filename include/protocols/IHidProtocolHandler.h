#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include <Windows.h>
#include <hidusage.h>
#include <hidpi.h>
#include "AdaptiveTrigger.h"

// Forward declarations
struct ControllerProfile;
struct IMUSample;

// HidParseResult：专用协议解析输出结构，由协议处理器填充并交由 GamepadHID 更新共享状态
struct TouchPoint {
    bool active = false;           // 触控点是否激活
    uint8_t id = 0;                // 触控追踪 ID（7 位）
    uint16_t x = 0, y = 0;        // 触控坐标（12 位：x 0-1919，y 0-1079）
};

struct HidParseResult {
    float lx = 0, ly = 0;          // 左摇杆 [-1, 1]
    float rx = 0, ry = 0;          // 右摇杆 [-1, 1]
    float triggerL = 0, triggerR = 0; // 扳机 [0, 1]

    // 硬件上报的原始轴数值（归一化前）
    int64_t rawLX = 0, rawLY = 0;
    int64_t rawRX = 0, rawRY = 0;
    uint32_t rawLT = 0, rawRT = 0;

    DWORD buttons = 0;             // CM_BTN_* 按钮位掩码
    bool valid = false;            // 处理器是否成功解析本次报告

    // 协议扩展数据（可选）
    TouchPoint touch[2] = {};      // 触摸板多点触控（最多 2 点）
    int batteryPercent = -1;       // 电池电量百分比（-1 表示未知）
    bool batteryCharging = false;  // 是否正在充电
    int8_t triggerStopL = -1;      // 扳机行程档位（-1 无，0 全行程，1 中档，2 短档）
    int8_t triggerStopR = -1;      // 扳机行程档位（-1 无，0 全行程，1 中档，2 短档）
};

// 专用 HID 协议处理器接口（DualSense、DualShock 4、Switch Pro 等实现此接口），
// GamepadHID 负责共享缓冲区、回报率统计、JSON 序列化与 Direct HID 轮询线程。
class IHidProtocolHandler {
public:
    virtual ~IHidProtocolHandler() = default;

    // 协议人类可读名称（例如 "DualSense"、"Switch Pro Controller"）
    virtual std::string GetProtocolName() const = 0;
    // 前端布局类型："playstation" / "nintendo" / "xbox" / "generic"
    virtual std::string GetLayoutType() const = 0;

    // 在 GamepadHID::Initialize() 中调用一次，构建轴与按钮映射配置
    virtual void BuildProfile(ControllerProfile& profile,
                              const std::string& driverFriendlyName) = 0;

    // 设备专属初始化（USB 握手、打开可写 HID 句柄、开启传感器等）；
    // 若打开了 writeHandle 需回填给调用方，GamepadHID 负责在销毁或断连时关闭句柄。
    virtual void ConfigureHidCaps(const HIDP_CAPS& caps) {}
    virtual void OnInitialize(const std::wstring& devicePath,
                              HANDLE& writeHandle) {}

    // 解析原始 HID 输入报告；返回 true 表示已完成解析并跳过通用 HidP_* 路径，false 则回退通用路径
    virtual bool ParseReport(const BYTE* report, DWORD size,
                             HidParseResult& result) { return false; }

    // IMU（陀螺仪 + 加速度计）解析接口；ParseReport() 之后调用，需遵守 maxSamples 上限
    virtual bool HasIMU() const { return false; }
    virtual void ParseIMU(const BYTE* report, DWORD size, uint64_t ts,
                          std::deque<IMUSample>& imuBuffer,
                          size_t maxSamples) {}

    virtual bool IsInitialized() const { return true; }

    // 震动输出；返回 true 表示已由协议处理，false 则回退 XInput 震动
    virtual bool SetVibration(float leftMotor, float rightMotor,
                              HANDLE writeHandle) { return false; }
    virtual bool HasRumble() const { return false; }

    // 灯光控制：RGB 灯条与 5 位玩家指示灯掩码
    virtual bool SetLightBar(uint8_t r, uint8_t g, uint8_t b,
                             HANDLE writeHandle) { return false; }
    virtual bool SetPlayerLED(uint8_t mask,
                              HANDLE writeHandle) { return false; }

    // 自适应扳机输出（DualSense 系列支持）
    virtual bool HasAdaptiveTriggers() const { return false; }
    virtual bool SetAdaptiveTrigger(bool isRight, const AdaptiveTriggerEffect& effect,
                                    HANDLE writeHandle) { return false; }

    // 按 VID:PID 创建对应的协议处理器，未匹配时返回 nullptr（走通用 HID 路径）
    static std::unique_ptr<IHidProtocolHandler> Create(DWORD vendorId,
                                                        DWORD productId);
};
