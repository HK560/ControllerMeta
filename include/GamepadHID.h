#pragma once
#define NOMINMAX
#include "protocols/IHidProtocolHandler.h" // for TouchPoint (must be after NOMINMAX)
#include "IDataProvider.h" // for LatencySample
#include <Windows.h>
#include <hidusage.h>
#include <hidpi.h>
#include <string>
#include <vector>
#include <deque>
#include <cstdint>
#include <mutex>
#include <atomic>
#include <thread>
#include <unordered_map>
#include "IGamepad.h"
#include "MadgwickAHRS.h"
#include "TriggerSampleRing.h"

class IHidProtocolHandler;

struct StickSample {
    float x;
    float y;
    uint64_t timestamp; // 使用 QueryPerformanceCounter 获取的微秒时间戳
    int64_t rawX = -1;  // 可选：原始 HID 轴值（X）
    int64_t rawY = -1;  // 可选：原始 HID 轴值（Y）
};

struct DebugAxisInfo {
    USHORT usagePage;
    USAGE usage;
    ULONG rawValue;
    LONG signedValue = 0;
    LONG logMin;
    LONG logMax;
    LONG physicalMin = 0;
    LONG physicalMax = 0;
    ULONG bitSize;
    ULONG reportCount = 0;
    UCHAR reportId = 0;
    float normalized;
    int role = 7;
};

// IMU 传感器样本（陀螺仪 + 加速度计）
struct IMUSample {
    float gyroX  = 0, gyroY  = 0, gyroZ  = 0;  // 角速度 (deg/s)
    float accelX = 0, accelY = 0, accelZ = 0;  // 加速度 (G)
    uint64_t timestamp = 0;                      // 微秒时间戳
};

// ─── 控制器轴映射配置 ────────────────────────
#include "mapping/GamepadProfile.h"
#include "mapping/MappingStrategy.h"

// ─── GamepadHID 类 ─────────────────────────────────────
// 核心 HID 实现类，负责原始输入解析、协议翻译和设备特化处理。

class GamepadHID : public IGamepad {
public:
    GamepadHID();
    ~GamepadHID();

    // 初始化 HID 设备，构建解析器所需的元数据和映射表
    void Initialize(HANDLE hDevice, PHIDP_PREPARSED_DATA preparsedData,
                    std::vector<uint8_t>& preparsedBuffer,
                    const std::wstring& devicePath,
                    USHORT usagePage, USHORT usage,
                    DWORD vendorId, DWORD productId);

    // 解析单个 HID 报告并提取轴/按钮数据
    void ParseHidReport(const BYTE* report, DWORD reportSize, uint64_t timestampUs = 0);

    // 使用 XInput 数据覆盖扳机值 (0-255)，用于解决 HID 合轴问题
    void OverrideTriggers(uint8_t lt, uint8_t rt, bool active);

    // 多控制器协议归属存在歧义时的运行时辅助门控
    static void SetCrossProtocolAssistsEnabled(bool enabled) {
        s_crossProtocolAssistsEnabled.store(enabled, std::memory_order_relaxed);
    }

    // IGamepad 接口实现
    std::string GetName() const override;
    std::string GetLayoutType() const override;
    GamepadProtocol GetProtocol() const override { return GamepadProtocol::HID; }
    std::string GetDevicePath() const override;
    const std::wstring& GetDevicePathW() const { return m_devicePath; }
    std::string GetStateJSON() override;
    bool PopulateStateDocument(rapidjson::Document& d, rapidjson::Value::AllocatorType& a) override;
    void SetVibration(float leftMotor, float rightMotor) override;
    bool HasNativeRumble() const override;
    void SetLightBar(uint8_t r, uint8_t g, uint8_t b) override;
    void SetPlayerLED(uint8_t mask) override;
    bool HasAdaptiveTriggers() const override;
    void SetAdaptiveTrigger(bool isRight, const struct AdaptiveTriggerEffect& effect) override;
    bool IsConnected() const override { return m_hDevice != nullptr; }
    bool HasProfile() const override;
    std::string GetDeviceInfoJSON() const override;
    std::string GetDebugReportJSON() const override;
    bool SupportsHidMonitor() const override { return true; }
    std::string GetHidMonitorSnapshotJSON() const override;
    std::string ProbeHidFeatureReportsJSON() const override;

    // IMU 支持
    bool HasIMU() const override { return m_hasIMU; }
    std::string GetIMUJSON() override;
    void ResetIMUFusion() override;

    // 陀螺仪校准
    void StartGyroCalibration(int durationMs);
    void CancelGyroCalibration();
    void ResetGyroBias();
    std::string GetGyroCalibrationStatusJSON();

    // 检查是否使用协议处理器
    bool HasProtocolHandler() const override { return m_protocolHandler != nullptr; }

    // 手动覆盖扳机值的辅助函数（接口层）
    void OverrideTriggers(float left, float right) override;

    // 多协议分组：关联的 XInput 槽位索引
    int GetXInputIndex() const override { return m_xinputIndex; }
    int GetResolvedXInputIndex() const override;
    void SetXInputIndex(int index) override {
        m_xinputIndex = index;
        if (index < 0) m_xcPairingMethod = "None";
    }
    bool SupportsXInput() const override;
    uint64_t GetSteamInputHandle() const override { return m_steamInputHandle; }
    void SetSteamInputHandle(uint64_t handle) override { m_steamInputHandle = handle; }

    // 设置此 HID 设备与 XInput 槽位配对所用的方法（用于诊断）
    void SetPairingMethod(const std::string& method) { m_xcPairingMethod = method; }

    // 映射识别模式（支持运行时强制切换）
    void SetMappingMode(MappingMode mode);
    MappingMode GetMappingMode() const { return m_mappingMode; }

    // 设置是否仅在摇杆变化时记录延迟（减少抖动对统计的影响）
    void SetLatencyOnlyOnStickChange(bool enabled) { m_onlyOnStickChange = enabled; }
    bool GetLatencyOnlyOnStickChange() const { return m_onlyOnStickChange; }
    void SetLatencyRecording(bool recording) { m_latencyRecording = recording; }
    bool IsLatencyRecording() const { return m_latencyRecording; }
    void ClearLatencyHistory() { std::lock_guard<std::mutex> lock(m_mutex); m_latencyHistory.clear(); m_latencyPending.clear(); }
    void SetLatencyAlgorithm(LatencyAlgorithm algo);

    // Direct HID 低延迟轮询模式（使用独立线程 + overlapped ReadFile，绕过消息队列）
    void StartDirectPoll();
    void StopDirectPoll();
    bool IsDirectPollActive() const { return m_directPollActive.load(); }

    // Stats-only 模式：极致轻量的回报率检测，跳过所有报告解析
    void SetStatsOnlyMode(bool enabled) { m_statsOnlyMode.store(enabled); }
    bool IsStatsOnlyMode() const { return m_statsOnlyMode.load(); }
    void SetStatsOnlyRawLatency(bool enabled) {
        m_statsOnlyRawLatency.store(enabled);
        // 清空旧模式的待发延迟样本，避免模式切换瞬间前端收到混杂数据
        std::lock_guard<std::mutex> lock(m_mutex);
        m_latencyPending.clear();
    }
    bool IsStatsOnlyRawLatency() const { return m_statsOnlyRawLatency.load(); }
    std::string GetStatsOnlyJSON();
    // 若 Direct HID 后台线程在最近 windowMs 毫秒内成功收到过报告则返回 true。
    // 用于 WM_INPUT 回退判断：Direct HID 静默时允许 WM_INPUT 路径处理数据。
    bool HasRecentDirectPollData(ULONGLONG windowMs = 500) const {
        ULONGLONG last = m_lastDirectPollReportTick.load(std::memory_order_relaxed);
        if (last == 0) return false;
        return (GetTickCount64() - last) <= windowMs;
    }

    // 设置通知窗口句柄（用于设备断开等异步事件通知）
    void SetNotifyWindow(HWND hwnd) { m_notifyHwnd = hwnd; }

    // 获取缓存的回报率（用于 WM_INPUT 批量投递时的时间戳估算）
    double GetCachedReportRate() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_cachedReportRate;
    }

    // 公开的时间戳获取方法（用于 WM_INPUT 批量投递）
    uint64_t GetTimestampUs() const;
    // 获取容器 ID
    GUID GetContainerId() const override { return m_containerId; }

    // 统计计算
    double CalcReportRate() const; // 计算当前回报率 (Hz)
    double CalcJitter() const;      // 计算抖动 (ms)

    // 设置/获取回报率计算的滑动窗口大小
    static void SetReportWindow(size_t n);
    static size_t GetReportWindow();

    // 设置/获取延迟和回报率的计算方法（中位数 vs 平均值）
    static void SetUseMedianCalculation(bool useMedian);
    static bool GetUseMedianCalculation();

    uint16_t GetVendorId() const override { return static_cast<uint16_t>(m_vendorId); }
    uint16_t GetProductId() const override { return static_cast<uint16_t>(m_productId); }
    void RefreshDbLookup() override;
    std::string GetDriverName() const override { return m_driverFriendlyName; }
    bool HasData() const { return !m_leftBuffer.empty() || !m_rightBuffer.empty(); }
    bool IsXInputIG() const { return m_isXInputIG; }
    bool IsGInputIG() const { return m_isGInputIG; }

private:
    struct HidMonitorDescriptorCache {
        std::vector<HIDP_VALUE_CAPS> inputValueCaps;
        std::vector<HIDP_VALUE_CAPS> outputValueCaps;
        std::vector<HIDP_VALUE_CAPS> featureValueCaps;
        std::vector<HIDP_BUTTON_CAPS> inputButtonCaps;
        std::vector<HIDP_BUTTON_CAPS> outputButtonCaps;
        std::vector<HIDP_BUTTON_CAPS> featureButtonCaps;
        std::vector<HIDP_LINK_COLLECTION_NODE> linkCollections;
        bool reportDescriptorLoaded = false;
        std::vector<uint8_t> reportDescriptorBytes;
        std::string reportDescriptorError;
        bool physicalDescriptorLoaded = false;
        std::vector<uint8_t> physicalDescriptorBytes;
        std::string physicalDescriptorError;
    };

    float NormalizeAxis(LONG value, LONG logicalMin, LONG logicalMax) const; // 轴值归一化

    // 把当前 m_triggerL / m_triggerR 压入逐报文采样环形缓冲。
    // 调用方必须已持有 m_mutex（ParseHidReport 的两条解析路径都在锁内调用）。
    void PushTriggerSampleLocked();

    // 所有协议路径解析完报告后调用，结合原始硬件值做精确变化检测并更新回报率统计
    void UpdatePollingStats(float lx, float ly, float rx, float ry, 
                            int64_t rawLX = -1, int64_t rawLY = -1, 
                            int64_t rawRX = -1, int64_t rawRY = -1);

    HANDLE m_hDevice = nullptr;
    std::vector<uint8_t> m_preparsedBuffer;
    PHIDP_PREPARSED_DATA m_preparsedData = nullptr;
    std::wstring m_devicePath;
    USHORT m_usagePage = 0;
    USHORT m_usage = 0;
    DWORD m_vendorId = 0;
    DWORD m_productId = 0;

    // 专用协议处理器（nullptr 时走通用 HID 路径）
    std::unique_ptr<IHidProtocolHandler> m_protocolHandler;

    // 是否为 XInput IG 设备（路径包含 "ig_"）
    bool m_isXInputIG = false;
    uint64_t m_lastXInputVibrationLogMs = 0;
    // 是否为 GameInput IG 设备（通过 GameInput API 识别）
    bool m_isGInputIG = false;

    HANDLE m_hidWriteHandle = INVALID_HANDLE_VALUE; // 直接 HID 写入句柄 (Switch Pro / DS4 / DS5)

    // 控制器映射 profile
    const ControllerProfile* m_profile = nullptr;
    ControllerProfile m_dynamicProfile = {};

    // 驱动层身份字符串（Initialize 时通过 SetupAPI 填充一次）
    std::string m_driverFriendlyName;   // DEVPKEY_Device_FriendlyName
    std::string m_driverHardwareId;     // DEVPKEY_Device_HardwareIds
    std::string m_driverDescription;    // DEVPKEY_Device_DeviceDesc
    std::string m_xcPairingMethod;      // "ContainerID" / "Sequential" / "None"
    uint64_t m_steamInputHandle = 0;     // 关联的 Steam Input 句柄（可选）

    MappingMode m_mappingMode = MappingMode::Auto; // 默认使用自动优先级识别

    // 设备数据库信息（由 DeviceDatabase 在 Initialize 末尾填充）
    std::string m_dbNameOverride;   // 自定义名称覆盖（为空时使用 OS 友好名称）
    std::string m_layoutType;       // "xbox" / "playstation" / "nintendo" / "generic"
    std::string m_connectionType;   // "USB" / "Bluetooth" / "Unknown"
    std::string m_controllerFamily; // "Xbox" / "PlayStation" / "Nintendo" / "Generic"

    // HID 能力描述
    HIDP_CAPS m_caps = {};
    
    std::vector<HIDP_VALUE_CAPS> m_axisCaps;
    HatBase m_hatBase = HatBase::ZeroBased; // 检测到的苦力帽基准（0 或 1）

    // 摇杆缓冲区
    std::deque<StickSample> m_leftBuffer;
    std::deque<StickSample> m_rightBuffer;

    // 逐报文扳机采样：前端 256 分度检测按报文累加，无法只靠推送周期内的最新值
    TriggerSampleRing m_triggerSamplesL;
    TriggerSampleRing m_triggerSamplesR;
    
    // 实时状态数据
    float m_triggerL = 0.0f;
    float m_triggerR = 0.0f;
    uint8_t m_xinputTriggerLT = 0; // XInput 覆盖值
    uint8_t m_xinputTriggerRT = 0;
    bool m_hasXInputTriggers = false;
    bool m_triggerStateDirty = false;
    // 检测到合轴扳机（LT/RT 共用一根轴）：同时按下会互相抵消，只能单侧测试
    bool m_triggerCombinedAxis = false;
    DWORD m_buttons = 0;

    // 触摸板与电池状态（由协议处理器填充）
    TouchPoint m_touchPoints[2] = {};
    int m_batteryPercent = -1;
    bool m_batteryCharging = false;
    int8_t m_triggerStopL = -1;
    int8_t m_triggerStopR = -1;

    // 延迟详细追踪
    std::deque<LatencySample> m_latencyHistory;
    std::deque<LatencySample> m_latencyPending;
    bool m_onlyOnStickChange = false;
    bool m_latencyRecording = false;
    int64_t m_lastRawLX = -1, m_lastRawLY = -1, m_lastRawRX = -1, m_lastRawRY = -1;
    float m_lastLX = 0, m_lastLY = 0, m_lastRX = 0, m_lastRY = 0;

    // 回报率统计用的时间戳队列
    std::deque<uint64_t> m_timestamps;
    uint64_t m_reportCounter = 0; // 累计接收的报告数量（用于触发按周期计算，避免队列满时恒成立）

    // 缓存的统计结果（在 ParseHidReport 中增量更新）
    double m_cachedReportRate = 0.0;
    double m_cachedJitter      = 0.0;
    double m_cachedLatency     = 0.0;
    double m_intervalSum = 0.0;    // 间隔累计
    int    m_intervalCount = 0;    // 样本计数

    // 调试用途的原始轴信息
    std::vector<DebugAxisInfo> m_debugAxes;
    std::vector<uint8_t> m_lastInputReport;
    uint64_t m_lastInputReportTimestamp = 0;
    uint8_t m_lastInputReportId = 0;
    std::vector<USAGE> m_lastButtonUsages;
    std::vector<USAGE> m_lastConsumerControlPressed;
    bool m_lastHatValid = false;
    LONG m_lastHatValue = -1;
    HidMonitorDescriptorCache m_hidMonitorDescriptorCache;

    // IMU 缓冲区与状态
    std::deque<IMUSample> m_imuBuffer;
    bool m_hasIMU = false;       // 当前设备是否支持 IMU
    bool m_imuEnabled = false;   // IMU 是否已激活（Switch Pro 需要子命令开启）
    static constexpr size_t k_maxIMUSamples = 512; // 缓冲区上限
    MadgwickAHRS m_ahrs;         // AHRS 姿态融合滤波器

    // 陀螺仪校准状态
    enum class GyroCalibrationState {
        Idle,
        Preparing,
        Collecting,
        Completed,
        Failed
    };
    GyroCalibrationState m_gyroCalibrationState = GyroCalibrationState::Idle;
    uint64_t m_calibrationStartTime = 0;
    int m_calibrationDurationMs = 0;
    int m_calibrationSampleCount = 0;
    float m_calibrationResultBiasX = 0.0f;
    float m_calibrationResultBiasY = 0.0f;
    float m_calibrationResultBiasZ = 0.0f;
    uint64_t m_calibrationTimestamp = 0;
    int m_calibrationCompletedFrames = 0;  // 用于延迟重置状态

    // 缓存的轴角色查找表（在 Initialize 时构建一次，避免每帧查找）
    std::unordered_map<USAGE, AxisRole> m_axisRoleMap;
    std::unordered_map<int, AxisRole>   m_axisIndexMap;

    // Page 0x000C (Consumer Control) usage 查询容量（Home/Guide 键常见位置）。
    // 容量来自 HidP_MaxUsageListLength，并在 Initialize 时限制到安全上限。
    ULONG m_consumerControlUsageCapacity = 0;
    bool m_lastConsumerControlPressedOverflow = false;

    // 高精度计时器频率
    static uint64_t s_qpcFreq;
    static bool s_qpcFreqInit;
    // 回报率计算窗口（样本数）
    static size_t s_reportWindow;
    // 延迟和回报率计算方法（true=中位数，false=平均值）
    static bool s_useMedianCalculation;
    static std::atomic<bool> s_crossProtocolAssistsEnabled;

    mutable std::mutex m_mutex;
    int m_xinputIndex = -1;
    GUID m_containerId = GUID_NULL;
    uint64_t m_lastHistorySendTs = 0;

    void CacheHidMonitorStaticDescriptors();
    void EnsureHidMonitorHeavyDescriptorsLoaded() const;
    bool LoadReportDescriptorBytes(std::vector<uint8_t>& bytes, std::string& error) const;
    bool LoadPhysicalDescriptorBytes(std::vector<uint8_t>& bytes, std::string& error) const;
    std::string BuildHidMonitorSnapshotJSONLocked() const;
    std::string BuildHidFeatureProbeJSON() const;

    // ─── Direct HID 轮询模式 ─────────────────────────────────────
    // 独立后台线程通过 overlapped ReadFile 直接读取 HID 报告，完全绕过消息队列。
    // 当 Direct HID 长时间未收到报告时（如 Xbox BT 驱动的焦点路由导致），
    // ProcessInput 会通过 HasRecentDirectPollData() 判断是否回退到 WM_INPUT 路径。
    HANDLE m_directReadHandle = INVALID_HANDLE_VALUE;
    HANDLE m_stopPollEvent    = nullptr;
    std::thread m_pollThread;
    std::atomic<bool>      m_directPollActive { false };
    // 上次后台 poll 线程成功解析报告的 GetTickCount64() 时间戳（毫秒）。
    // 0 = 尚未收到任何报告。用于判断 Direct HID 是否真正产出数据。
    std::atomic<ULONGLONG> m_lastDirectPollReportTick { 0 };
    void DirectPollThreadFunc();
    void StatsOnlyPollThreadFunc();

    // ─── Stats-only 模式专用成员 ─────────────────────────────
    // 独立的统计数据，避免与正常模式互相干扰。
    std::atomic<bool> m_statsOnlyMode { false };
    std::atomic<bool> m_statsOnlyRawLatency { true }; // 默认开启原始间隔记录
    mutable std::mutex m_soMutex;                // stats-only 专用锁
    std::deque<uint64_t> m_soTimestamps;         // 仅统计模式的时间戳队列
    double m_soReportRate = 0.0;
    double m_soJitter      = 0.0;
    double m_soLatency     = 0.0;
    uint64_t m_soReportCounter = 0; // StatsOnly 模式的独立累计计数器

    // 通知窗口句柄（用于设备断开等异步事件通知）
    HWND m_notifyHwnd = nullptr;
};
