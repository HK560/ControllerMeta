#pragma once
#include <string>
#include <vector>
#include <guiddef.h>
#include "DataSource.h"
#include "AdaptiveTrigger.h"
#include "rapidjson/document.h"

enum class GamepadProtocol {
    HID,
    XInput,
    DirectInput,
    GameInput,
    SteamInput   // 仅通过 Steam Input 可见的设备（Steam Controller / Steam Deck 内置手柄）
};

// IGamepad 接口：所有控制器协议（HID、XInput 等）的通用抽象基类
class IGamepad {
public:
    virtual ~IGamepad() = default;

    // 获取设备的人类可读名称
    virtual std::string GetName() const = 0;
    // 静态布局元数据，供切换设备时立即更新界面，无需等待输入报告。
    virtual std::string GetLayoutType() const { return "generic"; }
    // 获取设备使用的协议类型
    virtual GamepadProtocol GetProtocol() const = 0;
    // 获取设备的操作系统路径（唯一标识符）
    virtual std::string GetDevicePath() const = 0;
    // 获取玩家序号（主要用于 XInput，不适用则返回 -1）
    virtual int GetPlayerIndex() const { return -1; }

    // 返回包含当前状态的 JSON 字符串（回报率、按钮、轴数据），并按需清空内部缓冲区
    virtual std::string GetStateJSON() = 0;

    // 零拷贝状态填充：直接填充外部 RapidJSON Document，避免中间 JSON 字符串序列化与重复反序列化。
    // 返回 true 表示成功填充状态；返回 false 表示无数据变动或未重写该方法。
    virtual bool PopulateStateDocument(rapidjson::Document& d, rapidjson::Value::AllocatorType& a) {
        return false;
    }

    // 震动 / 反馈控制（范围 0.0 到 1.0）
    virtual void SetVibration(float leftMotor, float rightMotor) = 0;
    // 原生握把输出能力，不包含跨协议辅助路径。
    virtual bool HasNativeRumble() const { return false; }

    // 用于 XInput 扳机覆盖的辅助函数（绕过部分 HID 驱动中的合轴限制）
    virtual void OverrideTriggers(float left, float right) {}

    // 灯光与玩家指示灯控制（适用于 DualSense 等设备）
    virtual void SetLightBar(uint8_t r, uint8_t g, uint8_t b) {}
    virtual void SetPlayerLED(uint8_t mask) {}

    // 自适应扳机控制（适用于 DualSense / DualSense Edge）
    virtual bool HasAdaptiveTriggers() const { return false; }
    virtual void SetAdaptiveTrigger(bool isRight, const struct AdaptiveTriggerEffect& effect) {}

    // 设备是否具有已知的有效映射或配置逻辑
    virtual bool HasProfile() const { return true; }

    // 检查设备当前是否已连接且有响应
    virtual bool IsConnected() const = 0;

    // 硬件标识符（厂商 ID / 产品 ID）
    virtual uint16_t GetVendorId() const { return 0; }
    virtual uint16_t GetProductId() const { return 0; }

    // 在用户修改映射后重新查询 DeviceDatabase 以刷新名称与布局覆盖
    virtual void RefreshDbLookup() {}

    // 返回操作系统/驱动上报的原始设备名称（应用数据库覆盖前）
    virtual std::string GetDriverName() const { return ""; }

    // 以 JSON 格式返回详细的设备信息（能力、路径等），供检查面板使用
    virtual std::string GetDeviceInfoJSON() const = 0;

    // 用于开发者诊断的完整调试报告（HID 能力、数值与按钮集合等）
    virtual std::string GetDebugReportJSON() const { return "{}"; }

    // HID 监视器支持（隔离的高细节诊断视图）
    virtual bool SupportsHidMonitor() const { return false; }
    virtual std::string GetHidMonitorSnapshotJSON() const { return "{}"; }
    virtual std::string ProbeHidFeatureReportsJSON() const { return "{}"; }

    // IMU（陀螺仪 / 加速度计）支持
    virtual bool HasIMU() const { return false; }
    // 返回缓冲的 IMU 样本 JSON 并清空缓冲区，无数据时返回空字符串
    virtual std::string GetIMUJSON() { return ""; }
    // 重置 IMU 姿态融合滤波器（在开始新的 streaming 会话时调用）
    virtual void ResetIMUFusion() {}

    // 多协议分组：若此 HID 设备属于 Xbox 控制器，关联其对应的 XInput 槽位索引
    virtual int GetXInputIndex() const { return -1; }
    virtual int GetResolvedXInputIndex() const { return GetXInputIndex(); }
    virtual void SetXInputIndex(int index) {}
    virtual bool SupportsXInput() const { return false; }

    // 关联的 Steam Input 句柄（非 Steam 设备返回 0；纯 SteamInput 设备以此作为标识）
    virtual uint64_t GetSteamInputHandle() const { return 0; }
    virtual void SetSteamInputHandle(uint64_t) {}

    // 获取设备的容器 ID（用于跨协议匹配同一物理设备）
    virtual GUID GetContainerId() const {
        static const GUID empty = { 0 };
        return empty;
    }

    // 检查是否使用协议处理器（DS4、DS5、Switch Pro 等）
    // 协议处理器提供准确的扳机数据，不应被 XInput/GameInput 覆盖
    virtual bool HasProtocolHandler() const { return false; }

    // 数据源选择（Auto / XInput / GameInput / SteamInput）
    // 运行时缓存，避免每帧查询数据库
    virtual DataSource GetDataSource() const { return m_dataSource; }
    virtual void SetDataSource(DataSource ds) { m_dataSource = ds; }

    virtual std::string GetProtocolString() const {
        switch (GetProtocol()) {
            case GamepadProtocol::HID: return "HID";
            case GamepadProtocol::XInput: return "XInput";
            case GamepadProtocol::DirectInput: return "DirectInput";
            case GamepadProtocol::GameInput: return "GameInput";
            case GamepadProtocol::SteamInput: return "SteamInput";
            default: return "Unknown";
        }
    }

protected:
    DataSource m_dataSource = DataSource::Auto;
};
