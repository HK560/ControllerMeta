#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <mutex>

struct SteamControllerInfo {
    uint64_t    handle   = 0;
    std::string typeName;   // e.g. "PlayStation 5", "Xbox One / Series"
    int         typeId   = 0;
    int         gamepadIndex = -1; // Steam Input emulated XInput slot, if any
    bool        hasMotion = false;

    bool IsValid() const { return handle != 0; }
};

// Steam Input 运动传感器数据（由 GetMotionData 返回）
struct SteamMotionData {
    float rotQuatX = 0, rotQuatY = 0, rotQuatZ = 0, rotQuatW = 1;
    float posAccelX = 0, posAccelY = 0, posAccelZ = 0;
    float rotVelX = 0, rotVelY = 0, rotVelZ = 0;
    bool valid = false;
};

// 完整输入状态（用于 SteamInput 数据采集）
struct SteamInputState {
    float lx = 0, ly = 0;             // 左摇杆 [-1, 1]
    float rx = 0, ry = 0;             // 右摇杆 [-1, 1]
    float triggerL = 0, triggerR = 0; // 扳机 [0, 1]
    uint32_t buttons = 0;             // CM_BTN_* 掩码
    bool valid = false;
};

// 高频轮询所需的 Action Handle 快照（使用 uint64_t 避免依赖 steam_api.h）
struct SteamActionHandleSnapshot {
    uint64_t actionSet = 0;
    uint64_t ahMove = 0, ahCamera = 0, ahTriggerL = 0, ahTriggerR = 0;
    struct DigitalBtn { uint64_t handle; uint32_t mask; };
    std::vector<DigitalBtn> digitalBtns;
};

// Steam 服务接口
// 所有与 Steamworks SDK 相关的操作必须通过此接口调用，
// 业务代码（如 GamepadManager / ControllerMeta）禁止直接包含 steam_api.h
class ISteamService {
public:
    virtual ~ISteamService() = default;

    // 如果是通过 Steam 启动的（或需要重启到 Steam），返回 true
    virtual bool RestartIfNecessary() = 0;

    // 初始化 Steam API 及附属系统（如 Steam Input/Remote Storage）
    virtual bool Init() = 0;

    // 关闭 Steam API
    virtual void Shutdown() = 0;

    // 每一帧（或定时）调用，驱动 Steam 回调和 Steam Input 状态更新
    virtual void Update() = 0;

    // Steam 服务当前是否可用且已成功初始化
    virtual bool IsAvailable() const = 0;

    // 当前构建是否为 Steam 版本；业务代码用它选择 Steam 专用行为，不直接读编译宏。
    virtual bool IsSteamBuild() const = 0;

    // 当前 Steam 用户的 64-bit SteamID；非 Steam 版本或 Steam 不可用时返回 0。
    virtual uint64_t GetSteamId64() const = 0;

    // Steam build first-run setup: install bundled Steam Input VDF files.
    virtual bool EnsureSteamInputVdfInstalled() = 0;

    // ---- Steam Input 层 ----

    // 初始化/缓存 Action Handles（仅一次）
    virtual void InitInputActions() = 0;

    // 获取被 SteamInput 支持（且激活）的控制器列表
    virtual std::vector<SteamControllerInfo> GetControllers() const = 0;

    // 根据 Steam Input handle 查找控制器信息。未找到时返回 handle=0。
    virtual SteamControllerInfo FindByHandle(uint64_t handle) const = 0;

    // 根据 VID/PID 查找控制器信息（处理无线/有线、或同型号不同连接方式）
    virtual SteamControllerInfo FindByVidPid(uint16_t vid, uint16_t pid) const = 0;

    // 获取底层 IMU 运动数据
    virtual SteamMotionData GetMotionData(uint64_t handle) const = 0;

    // ── 高频轮询支持 ──

    // 锁定服务互斥量（供外部高频轮询线程安全调用 Steam API）
    virtual std::unique_lock<std::mutex> LockMutex() = 0;

    // 启动高频后台轮询（Update() 将跳过 RunFrame()）
    virtual void StartHighFrequencyPolling() = 0;

    // 停止高频后台轮询（恢复 Update() 正常行为）
    virtual void StopHighFrequencyPolling() = 0;

    // 获取 Action Handle 快照（供轮询线程使用）
    virtual SteamActionHandleSnapshot GetActionHandleSnapshot() const = 0;

    // 获取数字/模拟 Action 组合后的完整手柄状态
    virtual SteamInputState GetInputState(uint64_t handle) const = 0;

    // 成就
    virtual void UnlockAchievement(const char* apiName) = 0;
    virtual bool IsAchievementUnlocked(const char* apiName) const = 0;

    // 云存档（操作与本地 save_settings/load_settings 相同的 JSON 字符串）
    virtual bool SaveSettingsToCloud(const std::string& json) = 0;
    virtual bool LoadSettingsFromCloud(std::string& outJson) = 0;

    // DLC
    virtual bool IsDlcOwned(uint32_t appId) const = 0;

    // 覆盖层
    virtual void ActivateOverlay(const char* dialog) = 0;
    virtual void ActivateOverlayUrl(const char* url) = 0;

    // ---- Output / Feedback ----
    virtual void SetVibration(uint64_t handle,
                              float left,
                              float right,
                              float leftTrigger = 0.0f,
                              float rightTrigger = 0.0f) = 0;
    virtual void SetLEDColor(uint64_t handle, uint8_t r, uint8_t g, uint8_t b) = 0;
};

// 全局访问点，定义于 SteamService.cpp
ISteamService& SteamService();
