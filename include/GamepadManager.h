#pragma once
#define NOMINMAX
#include <Windows.h>
#include <hidusage.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <vector>
#include <deque>
#include <unordered_map>
#include <memory>
#include <atomic>
#include <cstdint>
#include <utility>
#include "IGamepad.h"
#include "GamepadHID.h"
#include "GamepadGameInput.h"
#include "GamepadSteamInput.h"
#include "ISteamService.h"
#include "WorkerThread.h"
#include "DeviceFilter.h"
#include <mutex>
#include <unordered_set>

#pragma comment(lib, "hid.lib")

class GamepadManager {
public:
    GamepadManager() = default;
    ~GamepadManager();

    // 在指定窗口上注册 HID 手柄的原始输入 (Raw Input)
    bool Register(HWND hwnd);

    // 处理 WM_INPUT 消息，读取并分发 HID 报告
    bool ProcessInput(LPARAM lParam);
    
    // 处理 GIDC_ARRIVAL 事件（设备插入）
    void ProcessArrival(HANDLE hDevice);

    // 启动/停止后台监控线程（XInput 探测、HID 配对与 Steam 同步）
    void StartMonitor(HWND notifyHwnd);
    void StopMonitor();

    // 检查 XInput API 是否在当前系统可用
    bool IsXInputAvailable() const;

    // 根据句柄获取已发现的 HID 设备实例
    std::shared_ptr<GamepadHID> GetHIDDevice(HANDLE handle);
    // 获取当前活动的设备（优选用户选择或第一个可用设备）
    std::shared_ptr<IGamepad> GetActiveDevice();
    // 验证旧输出对象仍属于当前连接列表，防止对已复用的 XInput 槽位发送停止。
    bool IsDevicePresent(const IGamepad* device) const;
    // 设置/获取当前选中的设备 ID（路径）
    void SetSelectedDeviceId(const std::string& id);
    std::string GetSelectedDeviceId() const;
    void SetUnifiedDeviceRecognitionEnabled(bool enabled);
    bool IsUnifiedDeviceRecognitionEnabled() const;
    bool IsUnifiedDeviceRecognitionDegraded() const;
    bool AreCrossProtocolAssistsEnabled() const {
        return m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed);
    }
    // 获取所有连接的逻辑设备（包括已配对的 HID 和独立的 XInput）
    std::vector<std::shared_ptr<IGamepad>> GetAllDevices() const;

    // ─── 设备屏蔽过滤与快照 ─────────────────────────
    struct BlockedDeviceRecord {
        std::string protocol;
        std::string displayName;
        std::string matchedRuleId;
        std::string blockReason = "direct"; // "direct" | "container_linked" | "xinput_linked"
        bool propagateToContainer = true;
        DeviceTreeInfo treeInfo;
    };

    struct ActiveDeviceFilterInfo {
        std::string id;
        std::string name;
        std::string protocol;
        DeviceTreeInfo treeInfo;
    };

    struct DeviceFilterStateSnapshot {
        std::vector<DeviceFilterRule> rules;
        std::vector<ActiveDeviceFilterInfo> activeDevices;
        std::vector<BlockedDeviceRecord> blockedDevices;
    };

    // 重新应用屏蔽规则：同步更新各协议活跃与已屏蔽列表，并仅对新解除屏蔽的 HID 触发重扫
    void ReloadDeviceFilterRules();
    DeviceFilterStateSnapshot GetDeviceFilterStateSnapshot() const;
    size_t GetBlockedDeviceCount() const;

    // 移除指定的设备实例
    void RemoveDevice(HANDLE hDevice);

    // 请求后台监控线程尽快执行一次 HID Raw Input 存活性对账（清理僵尸句柄并补扫漏报设备）
    void RequestHidReconcile();

    // 强制重置全部设备状态并重新枚举所有协议（用于极端断联/僵死场景手动恢复）
    void ForceResetDevices();

    // 设置全局输入采集模式：false=WM_INPUT（默认），true=Direct HID（低延迟轮询）
    void SetDirectHIDMode(bool enabled);
    bool IsDirectHIDMode() const { return m_directHIDMode; }

    // Stats-only 模式：极致轻量的回报率检测，跳过所有报告解析
    void SetStatsOnlyMode(bool enabled);
    bool IsStatsOnlyMode() const { return m_statsOnlyMode; }

    // Stats-only 模式延迟记录策略：true=原始间隔，false=平滑延迟
    void SetStatsOnlyRawLatency(bool enabled);
    bool IsStatsOnlyRawLatency() const { return m_statsOnlyRawLatency; }

    // 延迟记录模式：true=仅在摇杆变化时记录，false=每个报告都记录
    void SetOnlyOnStickChange(bool enabled);
    bool GetOnlyOnStickChange() const { return m_onlyOnStickChange; }

private:
    struct HidDiscoveryRequest {
        HANDLE handle = nullptr;
        uint64_t generation = 0;
    };

    struct HidInitializationReports {
        uint64_t generation = 0;
        std::deque<std::vector<uint8_t>> reports;
    };

    // 轮询需要主动更新的协议（XInput, DInput）以及执行设备配对逻辑
    void MonitorUpdate();
    void QueueInitialHidScan();
    bool ReconcileHidDevices();
    void QueueDeviceDiscovery(HANDLE hDevice);
    void ProcessPendingDeviceDiscovery();
    std::shared_ptr<IGamepad> GetActiveDeviceLocked();
    // 同步 Steam Input-only 逻辑设备。能匹配到 HID/XInput 时不单独显示。
    bool SyncSteamInputDevices(
        const std::vector<SteamControllerInfo>& controllers,
        const std::vector<DeviceFilterRule>& filterRules,
        std::vector<std::pair<std::string, std::string>>& lifecycleLogs);
    bool SyncGameInputDevices(
        const std::vector<GameInputHelper::DeviceSnapshot>& snapshots,
        const std::unordered_map<std::string, DeviceTreeInfo>& snapshotTreeInfos,
        const std::vector<DeviceFilterRule>& filterRules,
        std::vector<std::pair<std::string, std::string>>& lifecycleLogs);
    std::unordered_map<std::string, std::string> CollectBlockedContainersLocked() const;
    bool IsXInputSlotBlockedLocked(int slotIndex) const;
    void SyncXInputBlockedStateLocked(
        const std::vector<DeviceFilterRule>& filterRules,
        bool& changed);
    IGamepad* TryFindLocalDeviceForSteamController(const SteamControllerInfo& info) const;
    void UpdateEffectiveRecognitionStateLocked();

    // 发现并初始化新插入的 HID 设备；返回是否新增设备。
    // 仅在查重和插入设备表时短时间持有 m_deviceMutex，避免初始化期间消息重入。
    bool DiscoverDevice(HANDLE hDevice, uint64_t expectedGeneration);

    mutable std::mutex m_deviceMutex;  // Changed from recursive_mutex for better performance (2-3x faster)
    std::unique_ptr<WorkerThread> m_monitorThread;
    HWND m_notifyHwnd = nullptr;

    // 已连接的 HID 设备映射表 (句柄 -> 实例)
    std::unordered_map<void*, std::shared_ptr<GamepadHID>> m_hidDevices;
    std::unordered_map<void*, DeviceTreeInfo> m_activeHidTreeInfos;
    std::unordered_map<void*, uint64_t> m_blockedHidDeviceGenerations;
    std::unordered_map<void*, uint64_t> m_ignoredHidDeviceGenerations;
    std::unordered_map<void*, BlockedDeviceRecord> m_blockedHidDevices;
    std::unordered_map<std::string, BlockedDeviceRecord> m_blockedGameInputDevices;
    std::unordered_map<uint64_t, BlockedDeviceRecord> m_blockedSteamInputDevices;
    std::unordered_map<int, BlockedDeviceRecord> m_blockedXInputDevices;
    // 统一模式下被屏蔽的已配对 HID 所关联的 XInput 槽位（slot -> sourceRuleId），避免屏蔽 HID 后 XInput 槽位“复活”
    std::unordered_map<int, std::string> m_linkedBlockedXInputSlots;
    std::unordered_map<std::string, DeviceTreeInfo> m_activeGameInputTreeInfos;
    // 仅在 MonitorThread 中使用的 GameInput 设备树缓存，避免每次轮询重复调用 CM_* API
    std::unordered_map<std::string, DeviceTreeInfo> m_gameInputTreeCache;
    std::deque<HidDiscoveryRequest> m_pendingHidDiscoveryQueue;
    std::unordered_map<void*, uint64_t> m_pendingHidDiscoveryGenerations;
    std::unordered_map<void*, uint64_t> m_hidDiscoveryGenerations;
    std::unordered_map<void*, uint64_t> m_loggedHidDiscoveryFailureGenerations;
    std::unordered_map<void*, HidInitializationReports> m_pendingHidInitializationReports;
    bool m_initialHidScanPending = false;
    std::atomic<bool> m_hidReconcileRequested { false };
    std::atomic<bool> m_forceListPushPending { false };
    std::atomic<bool> m_filterStateChanged { false };
    uint32_t m_hidReconcileTickCounter = 0;
    // XInput 槽位 (0-3)
    std::shared_ptr<IGamepad> m_xinputSlots[4];
    // 仅在启用拆分识别时暴露的 GameInput 逻辑设备
    std::unordered_map<std::string, std::shared_ptr<GamepadGameInput>> m_gameInputDevices;
    // GameInput 端点集合代次；变化时刷新设备列表，让异步补全的马达能力立即生效。
    uint64_t m_lastGameInputDeviceSetGeneration = 0;
    // 纯 Steam Input 逻辑设备（handle -> 实例）
    std::unordered_map<uint64_t, std::shared_ptr<GamepadSteamInput>> m_steamInputDevices;
    std::string m_selectedDeviceId;

    // 配对状态：m_pairedSlots[i] == true 表示 XInput 第 i 个槽位已与某个 HID 设备关联，用于过滤重复显示
    bool m_pairedSlots[4] = {};
    // 是否需要重新执行配对逻辑（使用原子变量避免快速热插拔时的竞态条件）
    std::atomic<bool> m_needsRepair { true };
    bool m_unifiedDeviceRecognitionEnabled = true;
    bool m_unifiedRecognitionDegraded = false;
    std::atomic<bool> m_crossProtocolAssistsEnabled { true };

    std::vector<uint8_t> m_inputBuffer; // 用于读取 Raw Input 的临时缓冲区
    HWND m_hwnd = nullptr;
    // 当前全局输入采集模式；新设备发现时自动继承该模式。
    bool m_directHIDMode = true;
    bool m_statsOnlyMode = false;
    bool m_statsOnlyRawLatency = true; // 默认开启原始记录
    bool m_onlyOnStickChange = false;  // 默认记录所有报告
};
