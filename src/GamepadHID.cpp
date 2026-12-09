#include "GamepadHID.h"
#include "GamepadXInput.h"
#include "ISteamService.h"
#include "protocols/IHidProtocolHandler.h"
#include <Xinput.h>
#include <hidsdi.h>
#include "GamepadButtons.h"
#pragma comment(lib, "hid.lib")
#pragma comment(lib, "Xinput.lib")
#include <initguid.h>
#include <SetupAPI.h>
#include <cfgmgr32.h>
#include <devpkey.h>
#include <usbiodef.h>
#include <cwctype>

#ifndef GUID_DEVINTERFACE_HID
DEFINE_GUID(GUID_DEVINTERFACE_HID, 0x4D1E55B2L, 0xF16F, 0x11CF, 0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30);
#endif

#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "cfgmgr32.lib")
#pragma comment(lib, "hid.lib")

#include <ctime>
#include "resource.h"
#include "Logger.h"
#include "GameInputHelper.h"
#include "DeviceDatabase.h"
#include "HidMonitorService.h"
#include "SettingsManager.h"
#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"
#include <mutex>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>

using namespace rapidjson;

uint64_t GamepadHID::s_qpcFreq = 0;
bool GamepadHID::s_qpcFreqInit = false;
// 回报率计算滑动窗口大小。
// 默认 300 个样本：在 1000Hz 下约为 300ms 统计，在 8000Hz 下约为 37ms 统计。
size_t GamepadHID::s_reportWindow = 300;
// 延迟和回报率的计算算法：true 为中位数（对异常值更鲁棒），false 为平均值。
bool GamepadHID::s_useMedianCalculation = false;
std::atomic<bool> GamepadHID::s_crossProtocolAssistsEnabled { true };

// 使用 std::once_flag 保证 QPC 频率全局只初始化一次，确保线程安全。
static std::once_flag s_qpcInitFlag;
static uint64_t s_cachedQpcFreq = 0;
static constexpr ULONG kMaxConsumerControlUsages = 64;
static_assert(kMaxConsumerControlUsages > 0);
// HID 报告有效间隔过滤范围（微秒）：
// - 下限 30µs（~33.3kHz）：拦截 0 间隔及驱动内核缓冲积压后的连续排空脏点，
//   同时为 8kHz（125µs）及更高频设备留足调度抖动余量，避免单边截断。
// - 上限 100,000µs（100ms / 10Hz）：过滤休眠或空闲长停顿，避免拉歪实时回报率统计。
static constexpr double kMinValidReportIntervalUs = 30.0;
static constexpr double kMaxValidReportIntervalUs = 100000.0;
static_assert(kMinValidReportIntervalUs > 0.0 && kMinValidReportIntervalUs < kMaxValidReportIntervalUs);

static const char* AxisRoleToString(AxisRole role) {
    switch (role) {
        case AxisRole::LeftStickX: return "LeftStickX";
        case AxisRole::LeftStickY: return "LeftStickY";
        case AxisRole::RightStickX: return "RightStickX";
        case AxisRole::RightStickY: return "RightStickY";
        case AxisRole::TriggerLeft: return "TriggerLeft";
        case AxisRole::TriggerRight: return "TriggerRight";
        case AxisRole::TriggerCombined: return "TriggerCombined";
        case AxisRole::Ignored:
        default:
            return "Ignored";
    }
}

static std::string BytesToHexString(const uint8_t* data, size_t size) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(size * 3);
    for (size_t i = 0; i < size; ++i) {
        if (!out.empty()) out.push_back(' ');
        out.push_back(kHex[(data[i] >> 4) & 0x0F]);
        out.push_back(kHex[data[i] & 0x0F]);
    }
    return out;
}

static void InitializeQpcFrequency() {
    std::call_once(s_qpcInitFlag, []() {
        LARGE_INTEGER freq;
        if (QueryPerformanceFrequency(&freq)) {
            s_cachedQpcFreq = freq.QuadPart;
        }
    });
}

// 设置回报率统计窗口大小并限制在 [50, 2000] 的合理范围内。
void GamepadHID::SetReportWindow(size_t n) {
    s_reportWindow = std::clamp(n, (size_t)50, (size_t)2000);
}

size_t GamepadHID::GetReportWindow() {
    return s_reportWindow;
}

void GamepadHID::SetUseMedianCalculation(bool useMedian) {
    s_useMedianCalculation = useMedian;
}

bool GamepadHID::GetUseMedianCalculation() {
    return s_useMedianCalculation;
}

void GamepadHID::SetLatencyAlgorithm(LatencyAlgorithm algo) {
    SetUseMedianCalculation(algo == LatencyAlgorithm::Decent);
}

GamepadHID::GamepadHID() = default;

GamepadHID::~GamepadHID() {
    StopDirectPoll();
    if (m_hidWriteHandle != INVALID_HANDLE_VALUE) {
        CloseHandle(m_hidWriteHandle);
        m_hidWriteHandle = INVALID_HANDLE_VALUE;
    }
}

void GamepadHID::Initialize(HANDLE hDevice, PHIDP_PREPARSED_DATA preparsedData,
                                std::vector<uint8_t>& preparsedBuffer,
                                const std::wstring& devicePath,
                                USHORT usagePage, USHORT usage,
                                DWORD vendorId, DWORD productId) {
    m_hDevice = hDevice;
    m_preparsedBuffer = std::move(preparsedBuffer);
    m_preparsedData = reinterpret_cast<PHIDP_PREPARSED_DATA>(m_preparsedBuffer.data());
    m_devicePath = devicePath;
    m_usagePage = usagePage;
    m_usage = usage;
    m_vendorId = vendorId;
    m_productId = productId;
    m_batteryPercent = -1;
    m_batteryCharging = false;
    m_triggerStopL = -1;
    m_triggerStopR = -1;

    // ─── Container ID 获取 (核心配对标识) ───
    // 使用 Configuration Manager 获取设备的 Container ID。
    // Container ID 是 Windows 用来标识同一物理设备的唯一 GUID，
    // 即便该设备暴露了多个接口（如同时通过 HID 和 XInput 暴露），它们的 Container ID 也是一致的。
    // 这是实现多协议精准配对（HID ↔ XInput ↔ GameInput）的核心基石。
    m_containerId = GUID_NULL;
    DEVPROPTYPE propType;
    ULONG propSize = sizeof(GUID);
    CONFIGRET cr = CM_Get_Device_Interface_PropertyW(
        m_devicePath.c_str(),
        &DEVPKEY_Device_ContainerId,
        &propType,
        (PBYTE)&m_containerId,
        &propSize,
        0);
    const char* containerIdSource =
        (cr == CR_SUCCESS && m_containerId != GUID_NULL) ? "ConfigurationManager" : "none";
    
    // ─── 驱动层身份字符串获取 ───
    // FriendlyName (友好名称)、DeviceDesc (设备描述) 等是设备节点 (Device Node) 属性，而不是接口属性。
    // 正确的获取路径为：设备接口路径 -> 实例 ID (InstanceId) -> 定位节点 (DevNode) -> 读取节点属性。

    {
        // 1. 获取设备实例 ID (Device Instance ID) —— 这是接口级的属性
        WCHAR instanceId[512] = {};
        DEVPROPTYPE pt;
        ULONG sz = sizeof(instanceId);
        if (CM_Get_Device_Interface_PropertyW(m_devicePath.c_str(),
                &DEVPKEY_Device_InstanceId, &pt, (PBYTE)instanceId, &sz, 0) == CR_SUCCESS) {
            
            // 2. 根据实例 ID 定位到具体的设备节点
            DEVINST devInst = 0;
            if (CM_Locate_DevNodeW(&devInst, instanceId, CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) {
                
                // 3. 读取节点属性的辅助 Lambda 函数（处理宽字符到 UTF-8 的转换）
                auto readNodeProp = [&](DEVINST inst, const DEVPROPKEY& key, std::string& out) {
                    DEVPROPTYPE t;
                    WCHAR buf[256] = {};
                    ULONG len = sizeof(buf);
                    if (CM_Get_DevNode_PropertyW(inst, &key, &t, (PBYTE)buf, &len, 0) == CR_SUCCESS && buf[0] != L'\0') {
                        int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
                        if (n > 0) { out.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, buf, -1, &out[0], n, nullptr, nullptr); }
                        return true;
                    }
                    return false;
                };
                readNodeProp(devInst, DEVPKEY_Device_FriendlyName, m_driverFriendlyName);
                readNodeProp(devInst, DEVPKEY_Device_DeviceDesc,   m_driverDescription);

                // 4. 名称获取兜底方案 (USB Product String)
                // 对于通过 XInput 模拟出的 HID 设备，上述 FriendlyName 属性可能为空。
                // 改用 HidD_GetProductString 直接从 USB 设备描述符中读取（最可靠的名称来源）。
                if (m_driverFriendlyName.empty() && !m_devicePath.empty()) {
                    // 使用 0 访问权限打开，仅为读取元数据，不干扰内核级驱动的独占访问。
                    HANDLE hHid = CreateFileW(
                        m_devicePath.c_str(), 0,
                        FILE_SHARE_READ | FILE_SHARE_WRITE,
                        nullptr, OPEN_EXISTING, 0, nullptr);
                    if (hHid != INVALID_HANDLE_VALUE) {
                        WCHAR productW[256] = {};
                        if (HidD_GetProductString(hHid, productW, sizeof(productW)) && productW[0] != L'\0') {
                            int n = WideCharToMultiByte(CP_UTF8, 0, productW, -1, nullptr, 0, nullptr, nullptr);
                            if (n > 0) {
                                m_driverFriendlyName.resize(n - 1);
                                WideCharToMultiByte(CP_UTF8, 0, productW, -1, &m_driverFriendlyName[0], n, nullptr, nullptr);
                            }
                        }
                        CloseHandle(hHid);
                    }
                }
 
                // 5. XInput IG 设备特殊遍历
                // 部分 XInput IG 设备的 ProductString 获取会失败。此时需要向上遍历父节点，
                // 找到 Service 名为 "xusb22" (XnaComposite) 的节点并读取其描述。
                if (m_driverFriendlyName.empty()) {
                    DEVINST parentInst = 0;
                    DEVINST currentInst = devInst;
                    for (int level = 0; level < 4; ++level) {
                        if (CM_Get_Parent(&parentInst, currentInst, 0) != CR_SUCCESS)
                            break;
                        // 检查父节点的 Service 是否为 xusb22 (常见于通过 XBox 驱动挂载的设备)
                        std::string svcName;
                        if (readNodeProp(parentInst, DEVPKEY_Device_Service, svcName)
                            && _stricmp(svcName.c_str(), "xusb22") == 0) {
                            readNodeProp(parentInst, DEVPKEY_Device_DeviceDesc, m_driverFriendlyName);
                            if (!m_driverFriendlyName.empty()) {
                                LogToFrontend("[HID] Name from xusb22 parent: \"" + m_driverFriendlyName + "\"", "debug");
                            }
                            break;
                        }
                        currentInst = parentInst;
                    }
                }
 
                // 6. 硬件 ID 获取 (HardwareId 属于 MULTI_SZ 格式，仅取第一项)
                {
                    DEVPROPTYPE t;
                    WCHAR buf[512] = {};
                    ULONG len = sizeof(buf);
                    if (CM_Get_DevNode_PropertyW(devInst, &DEVPKEY_Device_HardwareIds, &t, (PBYTE)buf, &len, 0) == CR_SUCCESS) {
                        int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
                        if (n > 0) { m_driverHardwareId.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, buf, -1, &m_driverHardwareId[0], n, nullptr, nullptr); }
                    }
                }
            }
        }
    }


    if (cr != CR_SUCCESS) {
        // ─── SetupAPI 后备路径 ───
        // 当 Configuration Manager (CM) 在某些旧系统或异常路径格式下失败时，回退到 SetupAPI 枚举。
        HDEVINFO hDevInfo = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_HID, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (hDevInfo != INVALID_HANDLE_VALUE) {
            SP_DEVICE_INTERFACE_DATA interfaceData = { 0 };
            interfaceData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);
            for (DWORD i = 0; SetupDiEnumDeviceInterfaces(hDevInfo, NULL, &GUID_DEVINTERFACE_HID, i, &interfaceData); i++) {
                DWORD detailSize = 0;
                SetupDiGetDeviceInterfaceDetailW(hDevInfo, &interfaceData, NULL, 0, &detailSize, NULL);
                if (GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
                    std::vector<BYTE> buffer(detailSize);
                    SP_DEVICE_INTERFACE_DETAIL_DATA_W* detailData = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)buffer.data();
                    detailData->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
                    SP_DEVINFO_DATA devInfoData = { 0 };
                    devInfoData.cbSize = sizeof(SP_DEVINFO_DATA);
                    if (SetupDiGetDeviceInterfaceDetailW(hDevInfo, &interfaceData, detailData, detailSize, NULL, &devInfoData)) {
                    if (wcsstr(detailData->DevicePath, m_devicePath.c_str()) != NULL || 
                        wcsstr(m_devicePath.c_str(), detailData->DevicePath) != NULL) {
                        
                        // 获取 ContainerID (SetupAPI 路径)
                        if (SetupDiGetDevicePropertyW(hDevInfo, &devInfoData, &DEVPKEY_Device_ContainerId,
                                &propType, (PBYTE)&m_containerId, sizeof(GUID), NULL, 0) &&
                            m_containerId != GUID_NULL) {
                            containerIdSource = "SetupAPI";
                        }
 
                        // 获取 FriendlyName/DeviceDesc 等身份字符串
                        auto readSetupProp = [&](const DEVPROPKEY& key, std::string& out) {
                            DEVPROPTYPE pt;
                            WCHAR wbuf[256] = {};
                            DWORD cbNeeded = sizeof(wbuf);
                            if (SetupDiGetDevicePropertyW(hDevInfo, &devInfoData, &key, &pt,
                                    (PBYTE)wbuf, cbNeeded, nullptr, 0)) {
                                int n = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, nullptr, 0, nullptr, nullptr);
                                if (n > 0) { out.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, &out[0], n, nullptr, nullptr); }
                            }
                        };
                        if (m_driverFriendlyName.empty()) readSetupProp(DEVPKEY_Device_FriendlyName, m_driverFriendlyName);
                        if (m_driverDescription.empty())  readSetupProp(DEVPKEY_Device_DeviceDesc,   m_driverDescription);
                        
                        if (m_driverHardwareId.empty()) {
                            DEVPROPTYPE pt;
                            WCHAR wbuf[512] = {};
                            if (SetupDiGetDevicePropertyW(hDevInfo, &devInfoData, &DEVPKEY_Device_HardwareIds, &pt,
                                    (PBYTE)wbuf, sizeof(wbuf), nullptr, 0)) {
                                int n = WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, nullptr, 0, nullptr, nullptr);
                                if (n > 0) { m_driverHardwareId.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, &m_driverHardwareId[0], n, nullptr, nullptr); }
                            }
                        }
                        break;
                    }
                    }
                }
            }
            SetupDiDestroyDeviceInfoList(hDevInfo);
        }
    }

    if (m_containerId != GUID_NULL) {
        WCHAR guidW[64] = {};
        StringFromGUID2(m_containerId, guidW, 64);
        char guidMsg[128] = {};
        WideCharToMultiByte(CP_UTF8, 0, guidW, -1, guidMsg, sizeof(guidMsg), nullptr, nullptr);
        LogToFrontend(std::string("[HID][Recognition] Container ID resolved: value=") + guidMsg +
                      ", source=" + containerIdSource, "debug");
    } else {
        char logBuf[192];
        snprintf(logBuf, sizeof(logBuf),
                 "[HID][Recognition] Container ID unavailable: source=none, cmResult=0x%08lX",
                 static_cast<unsigned long>(cr));
        LogToFrontend(logBuf, "warn");
    }

    // 记录驱动层身份摘要（在日志视图可见，便于与调试报告关联）
    {
        std::string identMsg = "[HID] Driver identity: FriendlyName=\"" + m_driverFriendlyName
            + "\"  Desc=\"" + m_driverDescription
            + "\"  HwId=\"" + m_driverHardwareId + "\"";
        LogToFrontend(identMsg);
    }

    // XInput IG 设备预检（路径含 "ig_" 表示 Xbox 系列 HID 接口）
    bool isXInputIG = false;
    {
        std::wstring pathLower = devicePath;
        for (auto& c : pathLower) c = towlower(c);
        isXInputIG = (pathLower.find(L"ig_") != std::wstring::npos);
    }

    m_hasXInputTriggers = false;
    m_xinputTriggerLT = 0;
    m_xinputTriggerRT = 0;
    m_triggerStateDirty = false;
    m_triggerSamplesL.Clear();
    m_triggerSamplesR.Clear();

    // 初始化 QPC 频率
    if (!s_qpcFreqInit) {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        s_qpcFreq = freq.QuadPart;
        s_qpcFreqInit = true;
    }

    // ─── HID 能力获取 (Caps) ───
    const NTSTATUS capsStatus = HidP_GetCaps(m_preparsedData, &m_caps);
    if (capsStatus == HIDP_STATUS_SUCCESS) {
        char buf[512];
        snprintf(buf, sizeof(buf), "[HID] Caps: Usage=0x%04X, UsagePage=0x%04X, InputReportSize=%u, OutputReportSize=%u, FeatureReportSize=%u",
                 m_caps.Usage, m_caps.UsagePage, m_caps.InputReportByteLength, m_caps.OutputReportByteLength, m_caps.FeatureReportByteLength);
        LogToFrontend(buf);
 
        snprintf(buf, sizeof(buf), "[HID] Elements: Buttons=%u, Values=%u, LinkCollections=%u",
                 m_caps.NumberInputButtonCaps, m_caps.NumberInputValueCaps, m_caps.NumberLinkCollectionNodes);
        LogToFrontend(buf);

        // ─── 缓存并解析轴能力 (Value Caps) ───
        USHORT numValueCaps = m_caps.NumberInputValueCaps;
        if (numValueCaps > 0) {
            std::vector<HIDP_VALUE_CAPS> rawCaps(numValueCaps);
            if (HidP_GetValueCaps(HidP_Input, rawCaps.data(), &numValueCaps, m_preparsedData) == HIDP_STATUS_SUCCESS) {
                m_axisCaps.clear();
                m_hatBase = HatBase::ZeroBased; // 默认北为 0
 
                for (USHORT i = 0; i < numValueCaps; i++) {
                    USAGE usage = rawCaps[i].IsRange ? rawCaps[i].Range.UsageMin : rawCaps[i].NotRange.Usage;
 
                    // 1. 苦力帽 (Hat Switch) 检测：UsagePage 0x01, Usage 0x39
                    if (rawCaps[i].UsagePage == 0x01 && usage == 0x39) {
                        // 标准检查：如果逻辑最小值是 1，说明该手柄的 D-pad 方向是从 1 开始标记的。
                        if (rawCaps[i].LogicalMin == 1) {
                            m_hatBase = HatBase::OneBased;
                            LogToFrontend("[GamepadHID] Detected One-Based Hat Switch (North=1).", "debug");
                        } else {
                            m_hatBase = HatBase::ZeroBased;
                            LogToFrontend("[GamepadHID] Detected Zero-Based Hat Switch (North=0).", "debug");
                        }
                        continue; // 苦力帽不作为普通轴缓存
                    }
 
                    // 2. 有效轴过滤 (仅保留 Generic Desktop 或 Simulation Controls 页的输入)
                    if (rawCaps[i].UsagePage != 0x01 && rawCaps[i].UsagePage != 0x02) continue;
 
                    m_axisCaps.push_back(rawCaps[i]);
                }
 
                LogToFrontend("[GamepadHID] Cached " + std::to_string(m_axisCaps.size()) + " valid input axes.");
            }
        }
    } else {
        char logBuf[192];
        snprintf(logBuf, sizeof(logBuf),
                 "[HID][Recognition] HidP_GetCaps failed: VID=%04lX, PID=%04lX, status=0x%08lX",
                 static_cast<unsigned long>(vendorId), static_cast<unsigned long>(productId),
                 static_cast<unsigned long>(capsStatus));
        LogToFrontend(logBuf, "error");
    }

    // 直接查询最大同时激活的 usage 数；展开描述符提供的 16 位 UsageMin..UsageMax 范围在 0xFFFF 处可能回绕死循环
    const ULONG reportedConsumerCapacity =
        HidP_MaxUsageListLength(HidP_Input, 0x000C, m_preparsedData);
    m_consumerControlUsageCapacity =
        std::min(reportedConsumerCapacity, kMaxConsumerControlUsages);
    if (reportedConsumerCapacity > kMaxConsumerControlUsages) {
        LogToFrontend("[GamepadHID] Consumer Control usage capacity exceeded the safety limit and was clamped.", "warn");
    } else if (m_consumerControlUsageCapacity > 0) {
        LogToFrontend("[GamepadHID] Consumer Control input detected (Home/Guide candidate).", "info");
    }

    CacheHidMonitorStaticDescriptors();

    // 为已知设备（Switch Pro、DS4、DS5 等）创建专用协议处理器；返回 nullptr 则走通用 HidP_* 路径
    m_protocolHandler = IHidProtocolHandler::Create(vendorId, productId);
    LogToFrontend("[HID][Recognition] Protocol selected: VID=" + std::to_string(vendorId) +
                  ", PID=" + std::to_string(productId) + ", handler=\"" +
                  (m_protocolHandler ? m_protocolHandler->GetProtocolName() : "Generic HID") + "\".",
                  "info");

    m_profile = nullptr;
    m_isXInputIG = isXInputIG;
    
    MappingContext ctx{
        m_containerId, 
        vendorId, 
        productId,
        m_axisCaps,
        m_isXInputIG, 
        m_isGInputIG,
        m_driverFriendlyName,
        m_protocolHandler.get()
    };
    
    std::string mappingLog;
    if (MappingStrategyFactory::BuildProfile(m_mappingMode, ctx, m_dynamicProfile, mappingLog)) {
        m_profile = &m_dynamicProfile;
        LogToFrontend(std::string("[GamepadHID] ") + mappingLog, "info");
    }

    // 预先构建轴角色查找表，避免每次解析 HID 报告时重建
    m_axisRoleMap.clear();
    m_axisIndexMap.clear();
    if (m_profile) {
        for (const auto& am : m_profile->axes) {
            if (m_profile->matchByAxisIndex) {
                m_axisIndexMap[(int)am.usage] = am.role;
            } else {
                m_axisRoleMap[am.usage] = am.role;
            }
        }
    }

    if (m_protocolHandler) {
        m_protocolHandler->ConfigureHidCaps(m_caps);
        LogToFrontend("[HID][Handshake] Starting protocol initialization: handler=\"" +
                      m_protocolHandler->GetProtocolName() + "\".", "debug");
        m_protocolHandler->OnInitialize(m_devicePath, m_hidWriteHandle);

        m_hasIMU = m_protocolHandler->HasIMU();
        m_layoutType = m_protocolHandler->GetLayoutType();

        const bool writableHandleReady = m_hidWriteHandle && m_hidWriteHandle != INVALID_HANDLE_VALUE;
        const bool handlerCompleted = m_protocolHandler->IsInitialized();
        LogToFrontend("[HID][Handshake] Protocol initialization completed: handler=\"" +
                      m_protocolHandler->GetProtocolName() + "\", handlerCompleted=" +
                      (handlerCompleted ? "yes" : "no") +
                      ", writableChannel=" +
                      (writableHandleReady ? "open" : "unavailable") +
                      ", imuCapable=" + (m_hasIMU ? "yes" : "no") + ".",
                      (handlerCompleted && writableHandleReady) ? "info" : "warn");
    } else {
        LogToFrontend("[HID][Handshake] Skipped: Generic HID requires no protocol-specific handshake.", "debug");
    }

    // ─── 设备数据库查询（名称覆盖 + 布局类型）────────────────────────────────
    {
        auto dbEntry = DeviceDatabase::Instance().Lookup(
            static_cast<uint16_t>(vendorId),
            static_cast<uint16_t>(productId));
        if (dbEntry.has_value()) {
            m_dbNameOverride = dbEntry->name;
            if (!dbEntry->layout.empty()) {
                m_layoutType = dbEntry->layout;
            }
        }
    }

    // 布局类型自动检测（数据库未覆盖时生效）
    if (m_layoutType.empty()) {
        if (m_isXInputIG)   m_layoutType = "xbox";
        else                m_layoutType = "generic";
    }

    // 检测连接方式（USB / Bluetooth）
    m_connectionType = "Unknown";
    std::wstring pathLower = m_devicePath;
    for (auto& c : pathLower) c = towlower(c);

    if (pathLower.find(L"{00001124-0000-1000-8000-00805f9b34fb}") != std::wstring::npos ||
        pathLower.find(L"bthenum") != std::wstring::npos) {
        m_connectionType = "Bluetooth";
    } else if (pathLower.find(L"usb") != std::wstring::npos) {
        m_connectionType = "USB";
    }

    if (m_connectionType == "Unknown" && !m_driverHardwareId.empty()) {
        std::string hwIdLower = m_driverHardwareId;
        for (auto& c : hwIdLower) c = tolower(c);
        if (hwIdLower.find("bth") != std::string::npos) m_connectionType = "Bluetooth";
        else if (hwIdLower.find("usb") != std::string::npos) m_connectionType = "USB";
    }

    // 归一化控制器家族分类
    if (m_layoutType == "xbox")             m_controllerFamily = "Xbox";
    else if (m_layoutType == "playstation" || m_layoutType == "ds4" || m_layoutType == "ds5" || m_layoutType == "dse") m_controllerFamily = "PlayStation";
    else if (m_layoutType == "nintendo")    m_controllerFamily = "Nintendo";
    else {
        if (m_vendorId == 0x054C)      m_controllerFamily = "PlayStation";
        else if (m_vendorId == 0x057E) m_controllerFamily = "Nintendo";
        else if (m_vendorId == 0x045E) m_controllerFamily = "Xbox";
        else                           m_controllerFamily = "Generic";
    }

    if (m_isXInputIG) m_controllerFamily = "Xbox";

    LogToFrontend("[HID][Recognition] Identity finalized: name=\"" + GetName() +
                  "\", family=" + m_controllerFamily + ", layout=" + m_layoutType +
                  ", connection=" + m_connectionType + ", mappingMode=" +
                  std::to_string(static_cast<int>(m_mappingMode)) + ".", "info");

    // ─── 加载陀螺仪零偏（如果设备支持IMU） ───
    if (m_hasIMU) {
        std::string deviceId = std::to_string(m_vendorId) + ":" + std::to_string(m_productId);
        GyroBiasData bias = SettingsManager::Get().LoadGyroBias(deviceId);
        if (bias.timestamp > 0) {
            // 找到历史校准数据，应用零偏
            m_ahrs.SetGyroBias(bias.biasX, bias.biasY, bias.biasZ);
            m_calibrationResultBiasX = bias.biasX;
            m_calibrationResultBiasY = bias.biasY;
            m_calibrationResultBiasZ = bias.biasZ;
            m_calibrationTimestamp = bias.timestamp;

            char msg[256];
            snprintf(msg, sizeof(msg), "[IMU] Loaded gyro bias: X=%.3f, Y=%.3f, Z=%.3f (calibrated at %llu)",
                     bias.biasX, bias.biasY, bias.biasZ, bias.timestamp);
            LogToFrontend(msg, "info");
        }
    }
}

uint64_t GamepadHID::GetTimestampUs() const {
    InitializeQpcFrequency();

    if (s_cachedQpcFreq == 0) {
        return 0;
    }

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    // 整数运算避免浮点精度损失（8K 下每报告间隔仅 125µs）；10MHz QPC 下约 29 年才会溢出 uint64
    return (uint64_t)(now.QuadPart * 1000000ULL / s_cachedQpcFreq);
}

float GamepadHID::NormalizeAxis(LONG value, LONG logicalMin, LONG logicalMax) const {
    if (logicalMax == logicalMin) return 0.0f;
    float norm = ((float)(value - logicalMin) / (float)(logicalMax - logicalMin)) * 2.0f - 1.0f;
    return std::clamp(norm, -1.0f, 1.0f);
}

// ═══════════════════════════════════════════════════════════════
// ─── 回报率与延迟统计更新 ───
void GamepadHID::UpdatePollingStats(float lx, float ly, float rx, float ry, 
                                    int64_t rawLX, int64_t rawLY, int64_t rawRX, int64_t rawRY) {
    // 只有当积累了一定数量的时间戳（至少2个），且每 4 个报告触发一次计算，减少计算开销。
    // 降低阈值以支持蓝牙手柄的低频输入场景。
    m_reportCounter++;
    if (m_timestamps.size() < 2 || (m_reportCounter % 32) != 0) return;

    // 采用滑动窗口模式，基于 s_reportWindow 大小取最近的样本
    size_t count = std::min(m_timestamps.size(), s_reportWindow);
    size_t start = m_timestamps.size() - count;
    double totalInterval = 0;
    std::vector<double> intervals;
    intervals.reserve(count);
    for (size_t k = start + 1; k < m_timestamps.size(); k++) {
        if (m_timestamps[k] <= m_timestamps[k - 1]) continue;
        double iv = (double)(m_timestamps[k] - m_timestamps[k - 1]);
        // 过滤掉极短（驱动缓冲连续排空）或极长（空闲/休眠）的异常间隔
        if (iv >= kMinValidReportIntervalUs && iv < kMaxValidReportIntervalUs) {
            totalInterval += iv;
            intervals.push_back(iv / 1000.0); // 转换为毫秒存入
        }
    }
    if (intervals.empty()) return;

    double avgUs = totalInterval / intervals.size();
    double mean = avgUs / 1000.0;

    if (s_useMedianCalculation) {
        // 算法 A：使用中位数。能更准确地反映典型延迟，过滤掉个别因 CPU 调度产生的抖动。
        std::vector<double> sortedIntervals = intervals;
        std::sort(sortedIntervals.begin(), sortedIntervals.end());
        double medianMs = sortedIntervals[sortedIntervals.size() / 2];
        m_cachedLatency = medianMs;
        m_cachedReportRate = 1000.0 / medianMs;
    } else {
        // 算法 B：使用平均值。
        m_cachedLatency = mean;
        m_cachedReportRate = 1000000.0 / avgUs;
    }

    // 计算抖动 (Jitter)：标准差
    double variance = 0;
    for (double d : intervals) variance += (d - mean) * (d - mean);
    m_cachedJitter = std::sqrt(variance / intervals.size());

    // ─── 延迟历史记录 ───
    bool record = m_latencyRecording;
    if (m_onlyOnStickChange && record) {
        // 使用原始硬件值进行精确变动检测，杜绝浮点数精度误差导致的无效采样。
        bool changed = (rawLX != m_lastRawLX) || (rawLY != m_lastRawLY) || 
                       (rawRX != m_lastRawRX) || (rawRY != m_lastRawRY);
        if (!changed) {
            record = false;
        }
    }

    if (record) {
        LatencySample sample = { m_timestamps.back(), m_cachedLatency };
        m_latencyHistory.push_back(sample);
        m_latencyPending.push_back(sample);

        // 限制历史记录的长度，防止内存溢出
        while (m_latencyHistory.size() > s_reportWindow) {
            m_latencyHistory.pop_front();
        }

        // 限制未发送队列 (Pending)，防止前端断连时缓冲区无限增长
        static constexpr size_t MAX_LATENCY_PENDING = 2000;
        if (m_latencyPending.size() > MAX_LATENCY_PENDING) {
            m_latencyPending.pop_front();
        }
    }

    m_lastRawLX = rawLX; m_lastRawLY = rawLY; m_lastRawRX = rawRX; m_lastRawRY = rawRY;
    m_lastLX = lx; m_lastLY = ly; m_lastRX = rx; m_lastRY = ry;
}


// ─── 逐报文扳机采样 ──────────────────────────────────────────────
// 取整方式必须与 PopulateStateDocument 的序列化一致，否则界面上的 triggerL
// 与批次最后一个样本会差 1，看起来像是"记录错了格子"。
void GamepadHID::PushTriggerSampleLocked() {
    const auto toByte = [](float value) -> uint8_t {
        const long scaled = std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f);
        return static_cast<uint8_t>(scaled);
    };
    m_triggerSamplesL.Push(toByte(m_triggerL));
    m_triggerSamplesR.Push(toByte(m_triggerR));
}


// ─── 解析 HID 报告 ────────────────────────────────────────────────
// WM_INPUT 和 Direct HID 都会调用此函数
void GamepadHID::ParseHidReport(const BYTE* report, DWORD reportSize, uint64_t timestampUs) {
    if (!report || reportSize == 0 || !m_preparsedData) return;

    // Direct HID 线程：使用 try_lock + 重试机制，最小化丢弃的报告
    // WM_INPUT 路径：使用常规锁（阻塞是可接受的）

    std::unique_lock<std::mutex> lock(m_mutex, std::defer_lock);

    // 如果从 Direct HID 线程调用，尝试短暂重试
    if (m_directPollActive.load()) {
        // 尝试获取锁，最多 3 次尝试（总计约 30μs）
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (lock.try_lock()) {
                break;
            }
            // 短暂自旋等待：典型 CPU 速度下约 10μs
            for (volatile int i = 0; i < 100; ++i) {}
        }

        if (!lock.owns_lock()) {
            // 重试后仍无法获取锁，跳过本次报告
            return;
        }
    } else {
        // WM_INPUT 路径：阻塞锁是可以的
        lock.lock();
    }

    const uint64_t ts = (timestampUs > 0) ? timestampUs : GetTimestampUs();
    const bool hidMonitorEnabled = HidMonitorService::Get().IsEnabled();
    if (hidMonitorEnabled) {
        m_lastInputReport.assign(report, report + reportSize);
        m_lastInputReportTimestamp = ts;
        m_lastInputReportId = report[0];
    }

    // 专用协议处理器路径：返回 true 跳过通用 HidP_* 解析，返回 false 则回退通用路径
    if (m_protocolHandler) {
        HidParseResult result;
        if (m_protocolHandler->ParseReport(report, reportSize, result)) {
            // 握手 ACK 报文不包含手柄输入状态，直接返回避免产生零值样本
            if (!result.valid) {
                return;
            }
            m_timestamps.push_back(ts);
            if (m_timestamps.size() > 16000) m_timestamps.pop_front();

            const int64_t rawLX = result.rawLX;
            const int64_t rawLY = result.rawLY;
            const int64_t rawRX = result.rawRX;
            const int64_t rawRY = result.rawRY;

            static constexpr size_t MAX_STICK_SAMPLES = 5000;
            StickSample leftSample{ result.lx, result.ly, ts };
            leftSample.rawX = rawLX;
            leftSample.rawY = rawLY;
            m_leftBuffer.push_back(leftSample);

            StickSample rightSample{ result.rx, result.ry, ts };
            rightSample.rawX = rawRX;
            rightSample.rawY = rawRY;
            m_rightBuffer.push_back(rightSample);
            if (m_leftBuffer.size() > MAX_STICK_SAMPLES) {
                m_leftBuffer.pop_front();
            }
            if (m_rightBuffer.size() > MAX_STICK_SAMPLES) {
                m_rightBuffer.pop_front();
            }

            m_triggerL = result.triggerL;
            m_triggerR = result.triggerR;
            PushTriggerSampleLocked();
            m_buttons = result.buttons;
            m_lastButtonUsages.clear();
            m_lastConsumerControlPressed.clear();
            m_lastConsumerControlPressedOverflow = false;
            m_lastHatValid = false;
            m_lastHatValue = -1;

            m_touchPoints[0] = result.touch[0];
            m_touchPoints[1] = result.touch[1];
            if (result.batteryPercent >= 0) {
                m_batteryPercent = result.batteryPercent;
                m_batteryCharging = result.batteryCharging;
            }
            if (result.triggerStopL >= 0) {
                m_triggerStopL = result.triggerStopL;
            }
            if (result.triggerStopR >= 0) {
                m_triggerStopR = result.triggerStopR;
            }

            if (m_protocolHandler->HasIMU()) {
                m_protocolHandler->ParseIMU(report, reportSize, ts, m_imuBuffer, k_maxIMUSamples);

                // 陀螺仪校准逻辑
                if (m_gyroCalibrationState == GyroCalibrationState::Collecting && !m_imuBuffer.empty()) {
                    const IMUSample& lastSample = m_imuBuffer.back();
                    m_ahrs.CollectCalibrationSample(lastSample.gyroX, lastSample.gyroY, lastSample.gyroZ);
                    m_calibrationSampleCount++;

                    // 检查是否完成
                    uint64_t elapsed = ts - m_calibrationStartTime;
                    if (elapsed >= static_cast<uint64_t>(m_calibrationDurationMs) * 1000) {
                        float biasX, biasY, biasZ;
                        if (m_ahrs.FinishCalibration(biasX, biasY, biasZ)) {
                            m_calibrationResultBiasX = biasX;
                            m_calibrationResultBiasY = biasY;
                            m_calibrationResultBiasZ = biasZ;
                            m_calibrationTimestamp = static_cast<uint64_t>(std::time(nullptr));
                            m_ahrs.ResetOrientation();

                            // 先设置为 Completed 让前端显示结果
                            m_gyroCalibrationState = GyroCalibrationState::Completed;
                            m_calibrationCompletedFrames = 0;

                            // 保存到配置文件
                            std::string deviceId = std::to_string(m_vendorId) + ":" + std::to_string(m_productId);
                            GyroBiasData bias;
                            bias.biasX = biasX;
                            bias.biasY = biasY;
                            bias.biasZ = biasZ;
                            bias.timestamp = m_calibrationTimestamp;
                            SettingsManager::Get().SaveGyroBias(deviceId, bias);

                            // 记录校准结果
                            char msg[256];
                            snprintf(msg, sizeof(msg), "[Gyro] Calibration completed: X=%.3f, Y=%.3f, Z=%.3f (samples=%d)",
                                     biasX, biasY, biasZ, m_calibrationSampleCount);
                            LogToFrontend(msg, "info");
                        } else {
                            m_gyroCalibrationState = GyroCalibrationState::Failed;
                            m_calibrationCompletedFrames = 0;
                            LogToFrontend("[Gyro] Calibration failed: insufficient samples", "warn");
                        }
                    }
                }

                // 校准完成/失败后自动重置状态（延迟几帧让前端读取）
                if (m_gyroCalibrationState == GyroCalibrationState::Completed ||
                    m_gyroCalibrationState == GyroCalibrationState::Failed) {
                    m_calibrationCompletedFrames++;
                    if (m_calibrationCompletedFrames > 100) {  // 约1秒后重置，给前端足够时间读取
                        m_gyroCalibrationState = GyroCalibrationState::Idle;
                        m_calibrationCompletedFrames = 0;
                    }
                }
            }

            // 专用处理器绕过了 HidP_* 解析，需手动填充 m_debugAxes 供前端调试面板展示
            m_debugAxes.clear();

            float stickScale = 127.5f;
            int logMax = 255;
            int bitSize = 8;

            std::string pName = m_protocolHandler->GetProtocolName();
            if (pName == "DualSense" || pName == "DualShock 4") {
                stickScale = 128.0f;
            } else if (pName.find("Switch") != std::string::npos || pName.find("Joy-Con") != std::string::npos) {
                stickScale = 2048.0f;
                logMax = 4095;
                bitSize = 12;
            }

            DebugAxisInfo dbgLX;
            dbgLX.usagePage = HID_USAGE_PAGE_GENERIC;
            dbgLX.usage = HID_USAGE_GENERIC_X;
            dbgLX.rawValue = static_cast<ULONG>(result.rawLX);
            dbgLX.signedValue = static_cast<LONG>(result.rawLX);
            dbgLX.logMin = 0;
            dbgLX.logMax = logMax;
            dbgLX.physicalMin = 0;
            dbgLX.physicalMax = logMax;
            dbgLX.bitSize = bitSize;
            dbgLX.reportCount = 1;
            dbgLX.reportId = report[0];
            dbgLX.normalized = result.lx;
            dbgLX.role = static_cast<int>(AxisRole::LeftStickX);
            m_debugAxes.push_back(dbgLX);

            // Left Stick Y
            DebugAxisInfo dbgLY;
            dbgLY.usagePage = HID_USAGE_PAGE_GENERIC;
            dbgLY.usage = HID_USAGE_GENERIC_Y;
            dbgLY.rawValue = static_cast<ULONG>(result.rawLY);
            dbgLY.signedValue = static_cast<LONG>(result.rawLY);
            dbgLY.logMin = 0;
            dbgLY.logMax = logMax;
            dbgLY.physicalMin = 0;
            dbgLY.physicalMax = logMax;
            dbgLY.bitSize = bitSize;
            dbgLY.reportCount = 1;
            dbgLY.reportId = report[0];
            dbgLY.normalized = result.ly;
            dbgLY.role = static_cast<int>(AxisRole::LeftStickY);
            m_debugAxes.push_back(dbgLY);

            // Right Stick X
            DebugAxisInfo dbgRX;
            dbgRX.usagePage = HID_USAGE_PAGE_GENERIC;
            dbgRX.usage = HID_USAGE_GENERIC_Z;
            dbgRX.rawValue = static_cast<ULONG>(result.rawRX);
            dbgRX.signedValue = static_cast<LONG>(result.rawRX);
            dbgRX.logMin = 0;
            dbgRX.logMax = logMax;
            dbgRX.physicalMin = 0;
            dbgRX.physicalMax = logMax;
            dbgRX.bitSize = bitSize;
            dbgRX.reportCount = 1;
            dbgRX.reportId = report[0];
            dbgRX.normalized = result.rx;
            dbgRX.role = static_cast<int>(AxisRole::RightStickX);
            m_debugAxes.push_back(dbgRX);

            // Right Stick Y
            DebugAxisInfo dbgRY;
            dbgRY.usagePage = HID_USAGE_PAGE_GENERIC;
            dbgRY.usage = HID_USAGE_GENERIC_RZ;
            dbgRY.rawValue = static_cast<ULONG>(result.rawRY);
            dbgRY.signedValue = static_cast<LONG>(result.rawRY);
            dbgRY.logMin = 0;
            dbgRY.logMax = logMax;
            dbgRY.physicalMin = 0;
            dbgRY.physicalMax = logMax;
            dbgRY.bitSize = bitSize;
            dbgRY.reportCount = 1;
            dbgRY.reportId = report[0];
            dbgRY.normalized = result.ry;
            dbgRY.role = static_cast<int>(AxisRole::RightStickY);
            m_debugAxes.push_back(dbgRY);

            // Left Trigger
            DebugAxisInfo dbgLT;
            dbgLT.usagePage = HID_USAGE_PAGE_GENERIC;
            dbgLT.usage = HID_USAGE_GENERIC_RX;
            dbgLT.rawValue = static_cast<ULONG>(result.rawLT);
            dbgLT.signedValue = static_cast<LONG>(result.rawLT);
            dbgLT.logMin = 0;
            dbgLT.logMax = 255;
            dbgLT.physicalMin = 0;
            dbgLT.physicalMax = 255;
            dbgLT.bitSize = 8;
            dbgLT.reportCount = 1;
            dbgLT.reportId = report[0];
            dbgLT.normalized = result.triggerL * 2.0f - 1.0f; // Convert [0,1] to [-1,1]
            dbgLT.role = static_cast<int>(AxisRole::TriggerLeft);
            m_debugAxes.push_back(dbgLT);

            // Right Trigger
            DebugAxisInfo dbgRT;
            dbgRT.usagePage = HID_USAGE_PAGE_GENERIC;
            dbgRT.usage = HID_USAGE_GENERIC_RY;
            dbgRT.rawValue = static_cast<ULONG>(result.rawRT);
            dbgRT.signedValue = static_cast<LONG>(result.rawRT);
            dbgRT.logMin = 0;
            dbgRT.logMax = 255;
            dbgRT.physicalMin = 0;
            dbgRT.physicalMax = 255;
            dbgRT.bitSize = 8;
            dbgRT.reportCount = 1;
            dbgRT.reportId = report[0];
            dbgRT.normalized = result.triggerR * 2.0f - 1.0f; // Convert [0,1] to [-1,1]
            dbgRT.role = static_cast<int>(AxisRole::TriggerRight);
            m_debugAxes.push_back(dbgRT);

            UpdatePollingStats(result.lx, result.ly, result.rx, result.ry, 
                               result.rawLX, result.rawLY, result.rawRX, result.rawRY);
            lock.unlock();
            if (hidMonitorEnabled) {
                HidMonitorService::Get().NotifyRuntimeUpdate(this);
            }
            return;
        }
        // 处理器返回 false 时继续执行下方通用 HidP_* 解析（例如 DS4 摇杆走通用解析、IMU 走专用处理器）
    }

    // ─── 通用 HidP_* 解析路径 ────────────────────────────────────────────────
    // 当没有专用处理器，或者专用处理器选择回退到通用解析时执行此路径。

    // 获取当前报告的时间戳（单位：微秒）：
    // 1. 如果调用方传入了时间戳（例如 WM_INPUT 批量处理时的估算值），优先使用。
    // 2. 否则实时获取 QPC 时间戳，确保采集点的时效性。
    // 注意：系统性延迟会在计算回报率时通过差分抵消（interval = ts[n] - ts[n-1]）。
    m_timestamps.push_back(ts);

    // 保留最近 16000 个时间戳用于回报率统计：
    // 在 8000Hz 下约为 2 秒数据，在 1000Hz 下约为 16 秒数据。
    if (m_timestamps.size() > 16000) {
        m_timestamps.pop_front();
    }


    size_t numValueCaps = m_axisCaps.size();

    // 临时存储解析出的轴数据
    float lx = 0, ly = 0, rx = 0, ry = 0;
    float lt = 0, rt = 0;
    int64_t rawLX = -1, rawLY = -1, rawRX = -1, rawRY = -1;
    bool hasLX = false, hasLY = false, hasRX = false, hasRY = false, hasLT = false, hasRT = false;

    // 清空并重新填充调试用途的原始轴数据（用于前端展示 Raw Data）
    m_debugAxes.clear();

    for (size_t i = 0; i < numValueCaps; i++) {
        const auto& cap = m_axisCaps[i];

        // 获取当前轴的 Usage ID：
        // 如果是范围类型，取起始 Usage；否则取单个 Usage。
        USAGE capUsage;
        if (cap.IsRange) {
            capUsage = cap.Range.UsageMin;
        } else {
            capUsage = cap.NotRange.Usage;
        }

        //Initialize 中已完成过滤

        // 从 HID 报文中读取原始值
        ULONG value = 0;
        NTSTATUS status = HidP_GetUsageValue(
            HidP_Input, cap.UsagePage,
            0, capUsage,
            &value, m_preparsedData,
            (PCHAR)report, reportSize
        );

        if (status != HIDP_STATUS_SUCCESS) continue;

        LONG signedValue = (LONG)value;
        LONG logMin = cap.LogicalMin;
        LONG logMax = cap.LogicalMax;

        // ─── 无符号溢出修正 ───
        // 某些描述符（如 Xbox 360）在定义 16 位轴时会将 65535 标为最大值，但逻辑最小值设为 0。
        // 如果 BitSize 说明它应该是 32 位以内的数值，通过位移修正最大边界。
        if (logMax < logMin && cap.BitSize > 0 && cap.BitSize <= 32) {
            logMax = (1L << cap.BitSize) - 1;
        }

        // 收集调试信息（以便在前端查看每一个轴的原始读数、逻辑范围和位数）
        DebugAxisInfo dbg;
        dbg.usagePage = cap.UsagePage;
        dbg.usage = capUsage;
        dbg.rawValue = value;
        dbg.logMin = logMin;
        dbg.logMax = logMax;
        dbg.physicalMin = cap.PhysicalMin;
        dbg.physicalMax = cap.PhysicalMax;
        dbg.bitSize = cap.BitSize;
        dbg.reportCount = cap.ReportCount;
        dbg.reportId = cap.ReportID;

        // ─── 有符号值处理 ───
        // 如果逻辑最小值是负数，但 HidP_GetUsageValue 返回的是无符号截断值，则进行补码转换。
        if (logMin < 0 && signedValue > logMax) {
            ULONG bitSize = cap.BitSize;
            if (bitSize > 0 && bitSize <= 32) {
                LONG mask = (1L << bitSize);
                signedValue = signedValue - mask;
            }
        }
        dbg.signedValue = signedValue;

        // 轴值归一化：将原始值根据逻辑范围映射到 [-1.0, 1.0] 的浮点数
        float normalized = NormalizeAxis(signedValue, logMin, logMax);
        dbg.normalized = normalized;
        m_debugAxes.push_back(dbg);

        // ─── 轴角色映射 (Axis Role Mapping) ───
        // 根据 Profile 配置，将当前 HID 轴映射到具体的角色（如左摇杆、扳机等）
        AxisRole role = AxisRole::Ignored;
        
        if (m_profile && m_profile->matchByAxisIndex) {
            // 模式 A：基于轴索引查找。某些设备（如 Switch Pro）的 Usage 并不标准，
            // 此时根据 Initialize 中构建的索引表进行匹配。
            auto idxIt = m_axisIndexMap.find((int)i);
            if (idxIt != m_axisIndexMap.end()) {
                role = idxIt->second; // idxIt->second 存储的是预先映射好的 AxisRole
            }
        } else {
            // 模式 B：基于标准 HID Usage 查找。大多数通用控制器遵循此路径。
            auto it = m_axisRoleMap.find(capUsage);
            if (it != m_axisRoleMap.end()) {
                role = it->second;
            }
        }
        
        if (role == AxisRole::Ignored && m_layoutType == "generic") {
            // 通用配置的备选方案...
            if (!hasLX && capUsage == 0x30) role = AxisRole::LeftStickX;      // X
            else if (!hasLY && capUsage == 0x31) role = AxisRole::LeftStickY; // Y
            else if (!hasRX && (capUsage == 0x32 || capUsage == 0x33)) role = AxisRole::RightStickX; // Z or Rx
            else if (!hasRY && (capUsage == 0x34 || capUsage == 0x35)) role = AxisRole::RightStickY; // Ry or Rz
            else if (!hasLX) role = AxisRole::LeftStickX; 
            else if (!hasLY) role = AxisRole::LeftStickY;
            else if (!hasRX) role = AxisRole::RightStickX;
            else if (!hasRY) role = AxisRole::RightStickY;
            else if (!hasLT) role = AxisRole::TriggerLeft;
            else if (!hasRT) role = AxisRole::TriggerRight;
        }

        switch (role) {
            case AxisRole::LeftStickX:
                lx = normalized;
                rawLX = static_cast<int64_t>(value);
                hasLX = true;
                break;
            case AxisRole::LeftStickY:
                // HID 标准中 Y+ 通常代表向下，此处取反以符合前端渲染坐标系（Y+ 为上）
                ly = -normalized;
                rawLY = static_cast<int64_t>(value);
                hasLY = true;
                break;
            case AxisRole::RightStickX:
                rx = normalized;
                rawRX = static_cast<int64_t>(value);
                hasRX = true;
                break;
            case AxisRole::RightStickY:
                ry = -normalized; // 同理取反
                rawRY = static_cast<int64_t>(value);
                hasRY = true;
                break;
            case AxisRole::TriggerLeft:
                // 扳机通常是单向的，将归一化的 [-1, 1] 映射到 [0, 1]
                lt = (normalized + 1.0f) * 0.5f;
                hasLT = true;
                break;
            case AxisRole::TriggerRight:
                rt = (normalized + 1.0f) * 0.5f;
                hasRT = true;
                break;
            case AxisRole::TriggerCombined:
                // 组合轴处理：正值代表 RT，负值代表 LT（常见于标准 Xbox 360 HID 驱动）
                // 注意：这种驱动下 LT/RT 同时按下会相互抵消，导致读数为 0。
                // 该标记只增不减：它是设备映射的属性，用于前端提示"只能单侧测试"。
                m_triggerCombinedAxis = true;
                hasLT = true;
                hasRT = true;
                lt = std::max(0.0f,  normalized);
                rt = std::max(0.0f, -normalized);
                break;
            case AxisRole::Ignored:
            default:
                break;
        }
        dbg.role = static_cast<int>(role);
        m_debugAxes.back().role = dbg.role;
    }

    // 更新并暂存触发器数值
    m_triggerL = lt;
    m_triggerR = rt;

    bool hidButtonsValid = false;

    const bool crossProtocolAssistsEnabled = s_crossProtocolAssistsEnabled.load(std::memory_order_relaxed);
    if (!crossProtocolAssistsEnabled) {
        m_hasXInputTriggers = false;
        m_xinputTriggerLT = 0;
        m_xinputTriggerRT = 0;
    }

    // ─── GameInput 触发器覆盖 (可选) ───
    // 由于 Windows 自带的 HID Xbox 驱动存在严重的“合轴”问题（LT/RT 同时按下会抵消），
    // 如果识别到设备支持 GameInput 协议，我们优先从 GameInput 获取独立的触发器精度数据。
    if (crossProtocolAssistsEnabled && m_isGInputIG && m_containerId != GUID_NULL) {
        float giLT = 0, giRT = 0;
        if (GameInputHelper::Instance().GetTriggers(m_containerId, giLT, giRT)) {
            m_triggerL = giLT;
            m_triggerR = giRT;
        }
    }

    // 逐报文扳机采样：此时 m_triggerL/R 已包含本次报文的最终值（含 GameInput 覆盖）
    PushTriggerSampleLocked();

    // ─── 摇杆采样记录 (用于绘制轨迹图) ───
    static constexpr size_t MAX_STICK_SAMPLES = 10000;
    StickSample leftSample{ lx, ly, ts };
    leftSample.rawX = rawLX;
    leftSample.rawY = rawLY;
    m_leftBuffer.push_back(leftSample);

    StickSample rightSample{ rx, ry, ts };
    rightSample.rawX = rawRX;
    rightSample.rawY = rawRY;
    m_rightBuffer.push_back(rightSample);

    // 限制采样缓冲区大小，防止内存无限增长
    // 若缓冲区饱和（达到 10k 样本），则丢弃旧数据并限流记录日志。
    if (m_leftBuffer.size() > MAX_STICK_SAMPLES) {
        m_leftBuffer.pop_front();
    }
    if (m_rightBuffer.size() > MAX_STICK_SAMPLES) {
        m_rightBuffer.pop_front();
    }

    // ─── 按钮解析 (使用 Profile 映射) ───
    if (!hidButtonsValid) {
        m_buttons = 0;
        m_lastButtonUsages.clear();
        // 获取当前报文对应的按下按钮列表 (Usage Page 0x09 为按钮标准页)
        ULONG numButtons = HidP_MaxUsageListLength(HidP_Input, 0x09, m_preparsedData);
        if (numButtons > 0) {
            std::vector<USAGE> usageList(numButtons);
            ULONG usageLen = numButtons;
            NTSTATUS btnStatus = HidP_GetUsages(
                HidP_Input, 0x09, 0,
                usageList.data(), &usageLen,
                m_preparsedData, (PCHAR)report, reportSize
            );

            if (btnStatus == HIDP_STATUS_SUCCESS && m_profile) {
                m_lastButtonUsages.assign(usageList.begin(), usageList.begin() + usageLen);
                // 将原始按钮索引映射到 ControllerMeta 内部统一定义的 CM_BTN_* 常量
                for (ULONG j = 0; j < usageLen; j++) {
                    USAGE btn = usageList[j];
                    size_t idx = (size_t)btn - 1;
                    if (idx < m_profile->buttonMap.size()) {
                        m_buttons |= m_profile->buttonMap[idx];
                    }
                }
                // 成功的空按钮列表表示“当前未按下任何按钮”，而非按钮数据缺失
                hidButtonsValid = true;
            }
        }
    }

    // XInput IG Fallback：Steam Input 虚拟设备的 HID 报文可能不含按钮数据，回退读取 XInput
    if (crossProtocolAssistsEnabled && m_isXInputIG && !hidButtonsValid && m_xinputIndex >= 0) {
        XINPUT_STATE_T xinputState = {};
        DWORD result = GamepadXInput::GetState((DWORD)m_xinputIndex, &xinputState);
        if (result == ERROR_SUCCESS) {
            if (xinputState.Gamepad.wButtons & 0x0001) m_buttons |= CM_BTN_UP;
            if (xinputState.Gamepad.wButtons & 0x0002) m_buttons |= CM_BTN_DOWN;
            if (xinputState.Gamepad.wButtons & 0x0004) m_buttons |= CM_BTN_LEFT;
            if (xinputState.Gamepad.wButtons & 0x0008) m_buttons |= CM_BTN_RIGHT;
            if (xinputState.Gamepad.wButtons & 0x0010) m_buttons |= CM_BTN_START;
            if (xinputState.Gamepad.wButtons & 0x0020) m_buttons |= CM_BTN_BACK;
            if (xinputState.Gamepad.wButtons & 0x0040) m_buttons |= CM_BTN_L3;
            if (xinputState.Gamepad.wButtons & 0x0080) m_buttons |= CM_BTN_R3;
            if (xinputState.Gamepad.wButtons & 0x0100) m_buttons |= CM_BTN_LB;
            if (xinputState.Gamepad.wButtons & 0x0200) m_buttons |= CM_BTN_RB;
            if (xinputState.Gamepad.wButtons & 0x1000) m_buttons |= CM_BTN_A;
            if (xinputState.Gamepad.wButtons & 0x2000) m_buttons |= CM_BTN_B;
            if (xinputState.Gamepad.wButtons & 0x4000) m_buttons |= CM_BTN_X;
            if (xinputState.Gamepad.wButtons & 0x8000) m_buttons |= CM_BTN_Y;
        }
    }

    // Consumer Control (Page 0x000C)：部分手柄将 Home/Guide 键暴露在此页而非 Button 页（0x0009）
    // 在 Initialize() 中已收集这些 usage，此处统一查询并映射为 Guide（0x0400）。
    if (m_consumerControlUsageCapacity > 0) {
        std::array<USAGE, kMaxConsumerControlUsages> ccPressed{};
        ULONG ccLen = m_consumerControlUsageCapacity;
        m_lastConsumerControlPressed.clear();
        m_lastConsumerControlPressedOverflow = false;
        NTSTATUS ccStatus = HidP_GetUsages(
            HidP_Input, 0x000C, 0,
            ccPressed.data(), &ccLen,
            m_preparsedData, (PCHAR)report, reportSize
        );
        if (ccStatus == HIDP_STATUS_SUCCESS && ccLen > 0) {
            m_lastConsumerControlPressed.assign(ccPressed.begin(), ccPressed.begin() + ccLen);
            m_buttons |= CM_BTN_GUIDE; // Home
        } else if (ccStatus == HIDP_STATUS_BUFFER_TOO_SMALL) {
            // 激活按钮数超出诊断缓冲区上限，至少有一个按键被按下
            m_lastConsumerControlPressedOverflow = true;
            m_buttons |= CM_BTN_GUIDE;
        }
    }

    // 解析苦力帽 (D-pad)
    ULONG hatValue = 0;
    NTSTATUS hatStatus = HidP_GetUsageValue(
        HidP_Input, 0x01, 0, 0x39,
        &hatValue, m_preparsedData,
        (PCHAR)report, reportSize
    );
    m_lastHatValid = false;
    m_lastHatValue = -1;
    if (hatStatus == HIDP_STATUS_SUCCESS && m_profile) {
        m_lastHatValid = true;
        m_lastHatValue = static_cast<LONG>(hatValue);
        int dir = (int)hatValue;
        if (m_hatBase == HatBase::OneBased) {
            dir -= 1;
        }
        // dir：0=北, 1=东北, 2=东, 3=东南, 4=南, 5=西南, 6=西, 7=西北, <0 或 >7=中立
        switch (dir) {
            case 0: m_buttons |= CM_BTN_UP; break;
            case 1: m_buttons |= CM_BTN_UP | CM_BTN_RIGHT; break;
            case 2: m_buttons |= CM_BTN_RIGHT; break;
            case 3: m_buttons |= CM_BTN_DOWN | CM_BTN_RIGHT; break;
            case 4: m_buttons |= CM_BTN_DOWN; break;
            case 5: m_buttons |= CM_BTN_DOWN | CM_BTN_LEFT; break;
            case 6: m_buttons |= CM_BTN_LEFT; break;
            case 7: m_buttons |= CM_BTN_UP | CM_BTN_LEFT; break;
            default: break; // neutral
            // 中立
        }
    }

    // ─── 统计更新与回报率计算 ───
    UpdatePollingStats(lx, ly, rx, ry, rawLX, rawLY, rawRX, rawRY);

    // ─── IMU 解析 (特定处理器的补充解析) ───
    // 部分设备（如 DS4）可以使用通用的 HidP_* 解析轴，但其 IMU 数据位于非标准的偏移位置。
    // 如果存在专用处理器且支持 IMU，则调用其特定的解析函数。
    if (m_protocolHandler && m_protocolHandler->HasIMU()) {
        m_protocolHandler->ParseIMU(report, reportSize, ts, m_imuBuffer, k_maxIMUSamples);
    }

    lock.unlock();
    if (hidMonitorEnabled) {
        HidMonitorService::Get().NotifyRuntimeUpdate(this);
    }
}


// ─── 触发器值覆盖 (强制同步) ───
// 某些手柄在通过 HID 读取时，其扳机键可能是合并轴（无法在 HID 协议中同时按下两个侧键）
// 或者精度较低。如果检测到 XInput 配对，则可以使用这里的逻辑将 XInput 的
// 扳机数据强制覆盖到 HID 状态中，以获得更好的兼容性。
void GamepadHID::OverrideTriggers(uint8_t lt, uint8_t rt, bool active) {
    std::lock_guard<std::mutex> lock(m_mutex);

    // 如果设备使用了专用处理器（如 DS4, DS5），则不覆盖扳机，因为它们的原生 HID 报告已经提供了高精度独立扳机。
    if (m_protocolHandler) {
        m_hasXInputTriggers = false;
        return;
    }

    const bool triggerValueChanged = active &&
        (!m_hasXInputTriggers || m_xinputTriggerLT != lt || m_xinputTriggerRT != rt);

    // 默认情况下，如果提供了 XInput 数据（active），则用其覆盖 HID 扳机数值，解决 Xbox 兼容控制器的组合轴原生缺陷。
    m_hasXInputTriggers = active;
    if (m_hasXInputTriggers) {
        m_triggerL = lt / 255.0f;
        m_triggerR = rt / 255.0f;
        m_xinputTriggerLT = lt;
        m_xinputTriggerRT = rt;
        if (triggerValueChanged) {
            m_triggerStateDirty = true;
        }
    }
}

void GamepadHID::OverrideTriggers(float left, float right) {
    OverrideTriggers(static_cast<uint8_t>(left * 255.0f), static_cast<uint8_t>(right * 255.0f), true);
}

// ─── 设置马达振动 ───
std::string GamepadHID::GetLayoutType() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_layoutType;
}

bool GamepadHID::HasNativeRumble() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_protocolHandler && m_protocolHandler->HasRumble() && m_hidWriteHandle != INVALID_HANDLE_VALUE;
}

void GamepadHID::SetVibration(float leftMotor, float rightMotor) {
    IHidProtocolHandler* handler = nullptr;
    HANDLE writeHandle = INVALID_HANDLE_VALUE;
    bool isXInputIG = false;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        handler = m_protocolHandler.get();
        writeHandle = m_hidWriteHandle;
        isXInputIG = m_isXInputIG;
    }

    const int xinputIndex = GetResolvedXInputIndex();

    // 1. 优先尝试协议处理器路径 (针对原生支持 HID 振动的设备如 DS4, DS5, Switch Pro)
    // 协议处理器会构建设备特定的 HID 输出报告并直接下发。
    if (handler) {
        if (handler->SetVibration(leftMotor, rightMotor, writeHandle)) {
            return; // 处理器已成功发送专用指令，直接返回
        }
    }

    // 2. Windows XInput 回退路径
    if (xinputIndex != -1) {
        XINPUT_VIBRATION_T vib;
        vib.wLeftMotorSpeed = static_cast<WORD>(std::clamp(leftMotor, 0.0f, 1.0f) * 65535.0f);
        vib.wRightMotorSpeed = static_cast<WORD>(std::clamp(rightMotor, 0.0f, 1.0f) * 65535.0f);

        DWORD result = GamepadXInput::SetState(static_cast<DWORD>(xinputIndex), &vib);

        bool shouldLog = false;
        if (isXInputIG) {
            const uint64_t now = GetTickCount64();
            std::lock_guard<std::mutex> lock(m_mutex);
            // 仅限制日志频率；重复的停止包和震动保活仍正常下发。
            if (m_lastXInputVibrationLogMs == 0 || now - m_lastXInputVibrationLogMs >= 5000) {
                m_lastXInputVibrationLogMs = now;
                shouldLog = true;
            }
        }
        if (shouldLog) {
            char logBuf[256];
            snprintf(logBuf, sizeof(logBuf),
                "[XInput IG] Vibration command: L=%u R=%u, XInputSetState result=0x%08X",
                vib.wLeftMotorSpeed, vib.wRightMotorSpeed, result);
            LogToFrontend(logBuf, "debug");
        }
    }
}

// ─── 设置灯带颜色 (RGB) ───
void GamepadHID::SetLightBar(uint8_t r, uint8_t g, uint8_t b) {
    std::lock_guard<std::mutex> lock(m_mutex);
    // 仅针对支持此特性的原生协议处理器（如 DualShock 4, DualSense）
    if (m_protocolHandler) {
        m_protocolHandler->SetLightBar(r, g, b, m_hidWriteHandle);
    }
}

// ─── 设置玩家指示灯 (LED 位掩码) ───
void GamepadHID::SetPlayerLED(uint8_t mask) {
    std::lock_guard<std::mutex> lock(m_mutex);
    // 仅针对支持此特性的原生协议处理器（如 Switch Pro, WiiU Pro）
    if (m_protocolHandler) {
        m_protocolHandler->SetPlayerLED(mask, m_hidWriteHandle);
    }
}

bool GamepadHID::HasAdaptiveTriggers() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_protocolHandler && m_protocolHandler->HasAdaptiveTriggers();
}

void GamepadHID::SetAdaptiveTrigger(bool isRight, const AdaptiveTriggerEffect& effect) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_protocolHandler) {
        m_protocolHandler->SetAdaptiveTrigger(isRight, effect, m_hidWriteHandle);
    }
}

// ═══════════════════════════════════════════════════════════════
// Direct HID 低延迟轮询模式
// ═══════════════════════════════════════════════════════════════
// 使用独立后台线程 + overlapped ReadFile 直接读取 HID 报告，完全绕过 Windows 消息队列。
// 时间戳精度仅受 USB 回报率本身限制（通常 <0.1ms 误差），优于 WM_INPUT 路径（约 1-3ms 抖动）。

void GamepadHID::StartDirectPoll() {
    if (m_directPollActive.load()) return;
    if (m_devicePath.empty() || m_caps.InputReportByteLength == 0) {
        LogToFrontend("[DirectHID] Cannot start: device path or report size unavailable.", "warn");
        return;
    }

    // 以只读 + overlapped 方式打开设备文件。
    // FILE_SHARE_READ | FILE_SHARE_WRITE 允许与现有写入句柄（如 Switch Pro / DS4 / DS5）共存。
    HANDLE hRead = CreateFileW(
        m_devicePath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_OVERLAPPED,
        nullptr
    );
    if (hRead == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        char buf[128];
        snprintf(buf, sizeof(buf), "[DirectHID] Failed to open read handle (error %lu).", err);
        LogToFrontend(buf, "warn");
        return;
    }

    // 手动重置事件：WaitForMultipleObjects 精确感知到数据就绪或停止信号。
    HANDLE stopEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stopEvt) {
        CloseHandle(hRead);
        LogToFrontend("[DirectHID] Failed to create stop event.", "warn");
        return;
    }

    // 扩大内核层 HID 输入缓冲区深度，防止 8000Hz 级别设备在主线程卡顿时被丢包（默认仅 32 报告）
    if (!HidD_SetNumInputBuffers(hRead, 512)) {
        LogToFrontend("[DirectHID] Failed to increase HID input buffers. High poll rate devices may experience precision loss.", "warn");
    }

    m_directReadHandle = hRead;
    m_stopPollEvent    = stopEvt;
    // 预设 tick 为当前时刻：从启动瞬间起就让 HasRecentDirectPollData() 返回 true，
    // 防止 WM_INPUT 在首条 Direct HID 报告到达前（< 1 个轮询周期）趁虚而入写入脏时间戳。
    m_lastDirectPollReportTick.store(GetTickCount64(), std::memory_order_relaxed);
    m_directPollActive.store(true);

    if (m_statsOnlyMode.load()) {
        {
            std::lock_guard<std::mutex> soLock(m_soMutex);
            m_soTimestamps.clear();
            m_soReportRate = 0.0;
            m_soJitter = 0.0;
            m_soLatency = 0.0;
        }
        m_pollThread = std::thread(&GamepadHID::StatsOnlyPollThreadFunc, this);
        LogToFrontend("[DirectHID] Stats-only poll started for: " + GetName(), "info");
    } else {
        m_pollThread = std::thread(&GamepadHID::DirectPollThreadFunc, this);
        LogToFrontend("[DirectHID] Direct poll started for: " + GetName(), "info");
    }
}

void GamepadHID::StopDirectPoll() {
    if (!m_directPollActive.load() && !m_pollThread.joinable() && !m_stopPollEvent) return;

    // 先清标志，再发信号，线程的 while 循环条件和 wait 均会感知。
    m_directPollActive.store(false);
    m_lastDirectPollReportTick.store(0, std::memory_order_relaxed);
    if (m_stopPollEvent) {
        SetEvent(m_stopPollEvent);
    }

    if (m_pollThread.joinable()) {
        m_pollThread.join();
    }

    // 停止事件句柄由主线程关闭；读句柄由线程内部在退出前关闭。
    if (m_stopPollEvent) {
        CloseHandle(m_stopPollEvent);
        m_stopPollEvent = nullptr;
    }

    LogToFrontend("[DirectHID] Direct poll stopped for: " + GetName(), "info");
}

void GamepadHID::DirectPollThreadFunc() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    DWORD reportSize = m_caps.InputReportByteLength;
    std::vector<uint8_t> buf(reportSize);

    OVERLAPPED ov = {};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) {
        CloseHandle(m_directReadHandle);
        m_directReadHandle = INVALID_HANDLE_VALUE;
        return;
    }

    HANDLE handles[2] = { ov.hEvent, m_stopPollEvent };

    while (m_directPollActive.load()) {
        ResetEvent(ov.hEvent);

        // 异步读取 HID 报告
        BOOL ok = ReadFile(m_directReadHandle, buf.data(), reportSize, nullptr, &ov);
        if (!ok) {
            DWORD err = GetLastError();
            if (err != ERROR_IO_PENDING) {
                // 如果不是等待 IO 挂起，说明设备可能已经断开或发生了严重错误
                char logBuf[256];
                snprintf(logBuf, sizeof(logBuf),
                    "[DirectHID] Device I/O error (code %lu): %s",
                    err, GetName().c_str());
                LogToFrontend(logBuf, "error");

                // 标记轮询已停止并通知主循环尽快执行 HID 存活性对账清理
                m_directPollActive.store(false);
                m_lastDirectPollReportTick.store(0, std::memory_order_relaxed);
                if (m_notifyHwnd) {
                    PostMessage(m_notifyHwnd, WM_APP + 4, 0, 0);
                }
                break;
            }
        }

        // 等待数据就绪或停止信号
        DWORD w = WaitForMultipleObjects(2, handles, FALSE, INFINITE);

        if (w == WAIT_OBJECT_0) {
            // ─── 数据到达 ───
            DWORD bytesRead = 0;
            if (GetOverlappedResult(m_directReadHandle, &ov, &bytesRead, FALSE)) {
                if (bytesRead > 0) {
                    // 不传入外部时间戳，让解析逻辑内部获取最高精度的 QPC 时间
                    ParseHidReport(buf.data(), bytesRead);
                    // 刷新活动滴答数，防止 WM_INPUT 逻辑趁虚而入
                    m_lastDirectPollReportTick.store(GetTickCount64(), std::memory_order_relaxed);
                }
            } else {
                const DWORD err = GetLastError();
                if (m_directPollActive.load() && err != ERROR_OPERATION_ABORTED) {
                    char logBuf[256];
                    snprintf(logBuf, sizeof(logBuf),
                        "[DirectHID] Overlapped read failed (code %lu): %s",
                        err, GetName().c_str());
                    LogToFrontend(logBuf, "error");
                    m_directPollActive.store(false);
                    m_lastDirectPollReportTick.store(0, std::memory_order_relaxed);
                    if (m_notifyHwnd) {
                        PostMessage(m_notifyHwnd, WM_APP + 4, 0, 0);
                    }
                    break;
                }
            }
        } else {
            // ─── 停止事件或其它退出条件 ───
            CancelIo(m_directReadHandle);
            DWORD dummy = 0;
            // 强制等待 CancelIo 在退出前刷完所有操作
            GetOverlappedResult(m_directReadHandle, &ov, &dummy, TRUE);
            break;
        }
    }

    CloseHandle(ov.hEvent);
    CloseHandle(m_directReadHandle);
    m_directReadHandle = INVALID_HANDLE_VALUE;
}

// ═══════════════════════════════════════════════════════════════
// Stats-Only Poll: 极致轻量的回报率检测线程
// ═══════════════════════════════════════════════════════════════
// 与 DirectPollThreadFunc 共用句柄/事件基础设施，但完全跳过报告解析。
// 仅记录 QPC 时间戳并增量计算 reportRate / jitter / latency。

void GamepadHID::StatsOnlyPollThreadFunc() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    const DWORD reportSize = m_caps.InputReportByteLength;
    std::vector<uint8_t> buf(reportSize);

    OVERLAPPED ov = {};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) {
        CloseHandle(m_directReadHandle);
        m_directReadHandle = INVALID_HANDLE_VALUE;
        return;
    }

    HANDLE handles[2] = { ov.hEvent, m_stopPollEvent };

    LARGE_INTEGER qpcFreqLI;
    QueryPerformanceFrequency(&qpcFreqLI);
    const double qpcFreq = static_cast<double>(qpcFreqLI.QuadPart);

    while (m_directPollActive.load()) {
        ResetEvent(ov.hEvent);

        BOOL ok = ReadFile(m_directReadHandle, buf.data(), reportSize, nullptr, &ov);
        if (!ok) {
            DWORD err = GetLastError();
            if (err != ERROR_IO_PENDING) {
                m_directPollActive.store(false);
                m_lastDirectPollReportTick.store(0, std::memory_order_relaxed);
                if (m_notifyHwnd) {
                    PostMessage(m_notifyHwnd, WM_APP + 4, 0, 0);
                }
                break;
            }
        }

        DWORD w = WaitForMultipleObjects(2, handles, FALSE, INFINITE);

        if (w == WAIT_OBJECT_0) {
            DWORD bytesRead = 0;
            if (!GetOverlappedResult(m_directReadHandle, &ov, &bytesRead, FALSE)) {
                const DWORD err = GetLastError();
                if (m_directPollActive.load() && err != ERROR_OPERATION_ABORTED) {
                    m_directPollActive.store(false);
                    m_lastDirectPollReportTick.store(0, std::memory_order_relaxed);
                    if (m_notifyHwnd) {
                        PostMessage(m_notifyHwnd, WM_APP + 4, 0, 0);
                    }
                    break;
                }
            } else if (bytesRead > 0) {
                // ─── 核心：仅记录时间戳，不解析报告内容 ───
                LARGE_INTEGER now;
                QueryPerformanceCounter(&now);
                const uint64_t tsUs = static_cast<uint64_t>(
                    static_cast<double>(now.QuadPart) * 1000000.0 / qpcFreq);

                m_lastDirectPollReportTick.store(GetTickCount64(), std::memory_order_relaxed);

                // 锁内操作：推入时间戳 + 处理高频采样记录
                bool shouldUpdate = false;
                std::vector<double> intervals;
                double totalInterval = 0;
                LatencySample rawSample{};
                bool hasRawSample = false;
                {
                    std::lock_guard<std::mutex> soLock(m_soMutex);
                    m_soTimestamps.push_back(tsUs);
                    m_soReportCounter++;

                    if (m_soTimestamps.size() > 16000) {
                        m_soTimestamps.pop_front();
                    }

                    // Raw 模式下先在 soLock 内构造样本，释放后再入 m_mutex，避免同时持有两把锁
                    if (m_latencyRecording && m_statsOnlyRawLatency.load() && m_soTimestamps.size() >= 2) {
                        const uint64_t latest = m_soTimestamps.back();
                        const uint64_t previous = m_soTimestamps[m_soTimestamps.size() - 2];
                        if (latest > previous) {
                            const double intervalUs = static_cast<double>(latest - previous);
                            // 与统计窗口保持一致的极短间隔护栏（>= kMinValidReportIntervalUs），
                            // 拦截内核缓冲连续排空脏点，同时保留高回报率设备的正常调度抖动样本。
                            if (intervalUs >= kMinValidReportIntervalUs) {
                                rawSample = { tsUs, intervalUs / 1000.0 };
                                hasRawSample = true;
                            }
                        }
                    }

                    // 每 4 个报告更新一次统计值（用于 UI 标题栏显示的平滑值）
                    // 降低阈值以支持蓝牙手柄的低频输入场景。
                    if (m_soTimestamps.size() >= 2 && (m_soReportCounter % 32) == 0) {
                        shouldUpdate = true;
                        const size_t count = std::min(m_soTimestamps.size(), s_reportWindow);
                        const size_t start = m_soTimestamps.size() - count;
                        intervals.reserve(count);

                        for (size_t k = start + 1; k < m_soTimestamps.size(); k++) {
                            if (m_soTimestamps[k] <= m_soTimestamps[k - 1]) continue;
                            const double iv = static_cast<double>(
                                m_soTimestamps[k] - m_soTimestamps[k - 1]);
                            if (iv >= kMinValidReportIntervalUs && iv < kMaxValidReportIntervalUs) {
                                totalInterval += iv;
                                intervals.push_back(iv / 1000.0);
                            }
                        }
                    }
                }

                // 此时 soLock 已释放，仅持有 m_mutex 写入样本
                if (hasRawSample) {
                    std::lock_guard<std::mutex> lock(m_mutex);
                    m_latencyPending.push_back(rawSample);
                    static constexpr size_t MAX_LATENCY_PENDING = 2000;
                    if (m_latencyPending.size() > MAX_LATENCY_PENDING) {
                        m_latencyPending.pop_front();
                    }
                }

                // 锁外计算：保持 O(n log n) 复杂度在锁外，避免阻塞 IPC 读取
                if (shouldUpdate && !intervals.empty()) {
                    const double avgUs = totalInterval / intervals.size();
                    const double mean = avgUs / 1000.0;

                    double reportRate, latency;
                    if (s_useMedianCalculation) {
                        std::sort(intervals.begin(), intervals.end());
                        const double medianMs = intervals[intervals.size() / 2];
                        latency = medianMs;
                        reportRate = 1000.0 / medianMs;
                    } else {
                        latency = mean;
                        reportRate = 1000000.0 / avgUs;
                    }

                    double variance = 0;
                    for (const double d : intervals) variance += (d - mean) * (d - mean);
                    const double jitter = std::sqrt(variance / intervals.size());

                    {
                        std::lock_guard<std::mutex> soLock(m_soMutex);
                        m_soReportRate = reportRate;
                        m_soLatency = latency;
                        m_soJitter = jitter;
                    }

                    // 平滑模式：每个统计更新窗口记录一条延迟样本
                    if (m_latencyRecording && !m_statsOnlyRawLatency.load()) {
                        LatencySample sample = { tsUs, latency };
                        std::lock_guard<std::mutex> lock(m_mutex);
                        m_latencyPending.push_back(sample);

                        static constexpr size_t MAX_LATENCY_PENDING = 2000;
                        if (m_latencyPending.size() > MAX_LATENCY_PENDING) {
                            m_latencyPending.pop_front();
                        }
                    }
                }
            }
        } else {
            CancelIo(m_directReadHandle);
            DWORD dummy = 0;
            GetOverlappedResult(m_directReadHandle, &ov, &dummy, TRUE);
            break;
        }
    }

    CloseHandle(ov.hEvent);
    CloseHandle(m_directReadHandle);
    m_directReadHandle = INVALID_HANDLE_VALUE;
}

// ─── Stats-only JSON 序列化（极简） ───
std::string GamepadHID::GetStatsOnlyJSON() {
    double reportRate, jitter, latency;
    {
        std::lock_guard<std::mutex> soLock(m_soMutex);
        reportRate = m_soReportRate;
        jitter      = m_soJitter;
        latency     = m_soLatency;
    }

    // 回退机制：如果 stats-only 线程没有数据（蓝牙手柄在 Direct HID 模式下不发送报告），
    // 回退到使用 WM_INPUT 路径的缓存统计值。这确保了即使 Direct HID 阻塞，
    // 前端仍然能显示正确的回报率和延迟数据。
    if (reportRate == 0.0 && !HasRecentDirectPollData(500)) {
        std::lock_guard<std::mutex> lock(m_mutex);
        reportRate = m_cachedReportRate;
        jitter = m_cachedJitter;
        latency = m_cachedLatency;
    }

    // 从主锁提取待发送的延迟样本队列
    std::deque<LatencySample> pendingSnap;
    bool xinputPaired;
    bool hasGameInput;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        pendingSnap = std::move(m_latencyPending);
        m_latencyPending.clear();
        xinputPaired = (m_xinputIndex != -1);
        hasGameInput = (m_containerId != GUID_NULL);
    }

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type",           "gamepad_data",   a);
    d.AddMember("statsOnlyMode",  true,             a);
    d.AddMember("deviceName",     Value(GetName().c_str(), a), a);
    auto userEntry = DeviceDatabase::Instance().GetUserEntry(static_cast<uint16_t>(m_vendorId), static_cast<uint16_t>(m_productId));
    if (userEntry.has_value() && !userEntry->name.empty()) {
        d.AddMember("customName", Value(userEntry->name.c_str(), a), a);
    }
    d.AddMember("protocol",       "HID",            a);
    d.AddMember("dataSource",     "direct_hid",     a);
    d.AddMember("reportRate",       reportRate,     a);
    d.AddMember("latency",        latency,          a);
    d.AddMember("jitter",         jitter,           a);
    
    // UI badge 状态补全
    d.AddMember("hidActive",      true,             a);
    d.AddMember("xinputActive",   xinputPaired,     a);
    d.AddMember("gameInputActive", hasGameInput,    a);
    
    bool isDirectActive = IsDirectPollActive() && HasRecentDirectPollData(500);
    d.AddMember("isDirectActive", isDirectActive, a);
    
    if (s_crossProtocolAssistsEnabled.load(std::memory_order_relaxed) && SteamService().IsAvailable()) {
        const auto se = SteamService().FindByVidPid(GetVendorId(), GetProductId());
        if (se.IsValid()) {
            d.AddMember("steamInputType", Value(se.typeName.c_str(), a), a);
        }
    }

    d.AddMember("reportWindow",   (int)s_reportWindow, a);
    d.AddMember("useMedianCalculation", s_useMedianCalculation, a);

    // 回传控制状态供前端同步
    d.AddMember("latencyOnlyOnStickChange", m_onlyOnStickChange, a);
    d.AddMember("latencyRecording", m_latencyRecording, a);
    d.AddMember("statsOnlyRawLatency", m_statsOnlyRawLatency.load(), a);

    if (!pendingSnap.empty()) {
        Value latencyObj(kObjectType);
        Value tArr(kArrayType);
        Value vArr(kArrayType);
        for (const auto& ls : pendingSnap) {
            tArr.PushBack((uint64_t)ls.timestamp, a);
            vArr.PushBack(ls.intervalMs, a);
        }
        latencyObj.AddMember("t", tArr, a);
        latencyObj.AddMember("v", vArr, a);
        d.AddMember("newLatencySamples", latencyObj, a);
    }

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

bool GamepadHID::SupportsXInput() const {
    if (!s_crossProtocolAssistsEnabled.load(std::memory_order_relaxed)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    return m_xinputIndex != -1;
}

int GamepadHID::GetResolvedXInputIndex() const {
    if (!s_crossProtocolAssistsEnabled.load(std::memory_order_relaxed)) {
        return -1;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    return m_xinputIndex;
}

bool GamepadHID::PopulateStateDocument(Document& d, Document::AllocatorType& a) {
    // 采用双重优化：
    // 1. 锁内仅做最小拷贝/交换，持有锁时间控制在微秒级。
    // 2. 将耗时的 JSON 构建过程移到锁外。
    std::deque<StickSample> leftSnap, rightSnap;
    std::vector<DebugAxisInfo> debugSnap;
    double reportRate, jitter, latency;
    DWORD buttons;
    bool xinputPaired;
    bool hasOverrideTriggers;
    uint8_t trigLT, trigRT;
    float trigL, trigR;
    std::string profileName;
    // 逐报文扳机批次在锁内取走、锁外序列化（与摇杆缓冲区同样的策略）
    TriggerSampleBatch triggerBatchL, triggerBatchR;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_leftBuffer.empty() && m_rightBuffer.empty() && !m_triggerStateDirty) return false;

        // 采用 Swap（交换）操作而非 Copy（复制），对于大数组其性能优势极大
        leftSnap.swap(m_leftBuffer);
        rightSnap.swap(m_rightBuffer);

        debugSnap   = m_debugAxes;
        reportRate = m_cachedReportRate;
        jitter      = m_cachedJitter;
        latency     = m_cachedLatency;
        buttons     = m_buttons;
        xinputPaired        = (m_xinputIndex != -1);
        hasOverrideTriggers = m_hasXInputTriggers;
        trigLT      = m_xinputTriggerLT;
        trigRT      = m_xinputTriggerRT;
        trigL       = m_triggerL;
        trigR       = m_triggerR;
        triggerBatchL = ExtractTriggerBatch(m_triggerSamplesL);
        triggerBatchR = ExtractTriggerBatch(m_triggerSamplesR);
        m_triggerStateDirty = false;
        if (m_profile) profileName = m_profile->name;
    }
    // 锁在此释放，接下来的 JSON 处理将不阻塞数据生产线程。

    // 独立拷贝延迟历史（因为它可能很大，单独加锁以保持逻辑清晰）
    std::vector<LatencySample> latencySnap;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        latencySnap.assign(m_latencyHistory.begin(), m_latencyHistory.end());
    }

    // 在锁外完成 JSON 序列化
    d.SetObject();

    d.AddMember("type",        "gamepad_data", a);
    d.AddMember("deviceName",  Value(GetName().c_str(), a), a);
    auto userEntry = DeviceDatabase::Instance().GetUserEntry(static_cast<uint16_t>(m_vendorId), static_cast<uint16_t>(m_productId));
    if (userEntry.has_value() && !userEntry->name.empty()) {
        d.AddMember("customName", Value(userEntry->name.c_str(), a), a);
    }
    d.AddMember("reportRate", reportRate, a);
    d.AddMember("latency",     latency,     a);
    d.AddMember("jitter",      jitter,      a);
    d.AddMember("buttons",     (uint64_t)buttons, a);
    d.AddMember("hidActive",    true,           a);
    d.AddMember("xinputActive", xinputPaired,   a);
    d.AddMember("triggerCombinedAxis", m_triggerCombinedAxis, a);
    
    bool isDirectActive = IsDirectPollActive() && HasRecentDirectPollData(500);
    d.AddMember("isDirectActive", isDirectActive, a);

    if (hasOverrideTriggers) {
        d.AddMember("triggerL", (int)trigLT, a);
        d.AddMember("triggerR", (int)trigRT, a);
    } else {
        d.AddMember("triggerL", (int)std::round(trigL * 255.0f), a);
        d.AddMember("triggerR", (int)std::round(trigR * 255.0f), a);
    }
    // 上报本次推送周期内 HID 报文携带的全部扳机值（含重复值），前端逐元素记录。
    // 补强路径（triggerAssisted）会在 DataPipeline 里整批丢弃这些值，改由补强快照记录。
    AddTriggerBatchMember(d, "triggerBatchL", triggerBatchL, a);
    AddTriggerBatchMember(d, "triggerBatchR", triggerBatchR, a);
    AddTriggerBatchDroppedMember(d, triggerBatchL.dropped + triggerBatchR.dropped, a);

    if (!debugSnap.empty()) {
        Value axes(kArrayType);
        for (const auto& dbg : debugSnap) {
            Value entry(kObjectType);
            entry.AddMember("page", (int)dbg.usagePage, a);
            entry.AddMember("usage",(int)dbg.usage,     a);
            entry.AddMember("raw",  (uint64_t)dbg.rawValue, a);
            entry.AddMember("min",  (int)dbg.logMin,    a);
            entry.AddMember("max",  (int)dbg.logMax,    a);
            entry.AddMember("bits", (int)dbg.bitSize,   a);
            entry.AddMember("norm", dbg.normalized,     a);
            entry.AddMember("role", Value(AxisRoleToString(static_cast<AxisRole>(dbg.role)), a), a);
            axes.PushBack(entry, a);
        }
        d.AddMember("debugAxes", axes, a);
    }

    if (!profileName.empty()) {
        d.AddMember("profileName", Value(profileName.c_str(), a), a);
    }

    if (!m_layoutType.empty()) {
        d.AddMember("layoutType", Value(m_layoutType.c_str(), a), a);
    }

    d.AddMember("hasAdaptiveTriggers", HasAdaptiveTriggers(), a);

    {
        Value tpArr(kArrayType);
        TouchPoint tpSnap[2];
        int batPct;
        bool batChg;
        int8_t stopL, stopR;
        {
            std::lock_guard<std::mutex> lock2(m_mutex);
            tpSnap[0] = m_touchPoints[0];
            tpSnap[1] = m_touchPoints[1];
            batPct = m_batteryPercent;
            batChg = m_batteryCharging;
            stopL = m_triggerStopL;
            stopR = m_triggerStopR;
        }
        for (int i = 0; i < 2; ++i) {
            Value tp(kObjectType);
            tp.AddMember("active", tpSnap[i].active, a);
            tp.AddMember("id", (int)tpSnap[i].id, a);
            tp.AddMember("x", (int)tpSnap[i].x, a);
            tp.AddMember("y", (int)tpSnap[i].y, a);
            tpArr.PushBack(tp, a);
        }
        d.AddMember("touchpad", tpArr, a);

        if (batPct >= 0) {
            d.AddMember("batteryPercent", batPct, a);
            d.AddMember("batteryCharging", batChg, a);
        }
        if (stopL >= 0) {
            d.AddMember("triggerStopL", static_cast<int>(stopL), a);
        }
        if (stopR >= 0) {
            d.AddMember("triggerStopR", static_cast<int>(stopR), a);
        }
    }

    auto buildStickArray = [&](const std::deque<StickSample>& samples) {
        Value arr(kArrayType);
        for (const auto& s : samples) {
            Value p(kObjectType);
            p.AddMember("x", s.x, a);
            p.AddMember("y", s.y, a);
            p.AddMember("t", (uint64_t)s.timestamp, a);
            if (s.rawX >= 0) {
                p.AddMember("rawX", (uint64_t)s.rawX, a);
            }
            if (s.rawY >= 0) {
                p.AddMember("rawY", (uint64_t)s.rawY, a);
            }
            arr.PushBack(p, a);
        }
        return arr;
    };

    d.AddMember("leftStick",  buildStickArray(leftSnap),  a);
    d.AddMember("rightStick", buildStickArray(rightSnap), a);

    // 延迟样本仅增量推送上次刷新后的新点，保持低 IPC 开销
    std::deque<LatencySample> pendingSnap;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        pendingSnap = std::move(m_latencyPending);
        m_latencyPending.clear();
    }

    if (!pendingSnap.empty()) {
        Value latencyObj(kObjectType);
        Value tArr(kArrayType);
        Value vArr(kArrayType);
        for (const auto& ls : pendingSnap) {
            tArr.PushBack((uint64_t)ls.timestamp, a);
            vArr.PushBack(ls.intervalMs, a);
        }
        latencyObj.AddMember("t", tArr, a);
        latencyObj.AddMember("v", vArr, a);
        d.AddMember("newLatencySamples", latencyObj, a);
    }
    
    d.AddMember("latencyOnlyOnStickChange", m_onlyOnStickChange, a);
    d.AddMember("latencyRecording", m_latencyRecording, a);
    d.AddMember("reportWindow", (int)s_reportWindow, a);
    d.AddMember("useMedianCalculation", s_useMedianCalculation, a);

    return true;
}

std::string GamepadHID::GetStateJSON() {
    Document d;
    auto& a = d.GetAllocator();
    if (!PopulateStateDocument(d, a)) return "";

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

std::string GamepadHID::GetIMUJSON() {
    using namespace rapidjson;

    // 锁内拷贝并清空缓冲区
    std::deque<IMUSample> samples;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_imuBuffer.empty()) return "";
        samples.swap(m_imuBuffer);
    }

    // 锁外：对每个样本运行 AHRS 滤波器并序列化
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    Value arr(kArrayType);
    for (const auto& s : samples) {
        // DS5/DS4/Switch Pro 的 IMU 坐标系已经是 Z-up（重力在 Z 轴），
        // 与 Madgwick 滤波器的假设一致，无需输入坐标变换。
        m_ahrs.UpdateWithTimestamp(s.gyroX, s.gyroY, s.gyroZ,
                                   s.accelX, s.accelY, s.accelZ,
                                   s.timestamp);

        // Madgwick 输出四元数在 Z-up 坐标系，Three.js 使用 Y-up 坐标系
        // Z-up → Y-up 变换：qx' = qx, qy' = -qz, qz' = qy, qw' = qw
        float qw, qx, qy, qz;
        m_ahrs.GetQuaternion(qw, qx, qy, qz);
        float out_qx = qx, out_qy = -qz, out_qz = qy;

        Value obj(kObjectType);
        obj.AddMember("gx", s.gyroX, a);
        obj.AddMember("gy", s.gyroY, a);
        obj.AddMember("gz", s.gyroZ, a);
        obj.AddMember("ax", s.accelX, a);
        obj.AddMember("ay", s.accelY, a);
        obj.AddMember("az", s.accelZ, a);
        obj.AddMember("qx", out_qx, a);
        obj.AddMember("qy", out_qy, a);
        obj.AddMember("qz", out_qz, a);
        obj.AddMember("qw", qw, a);
        obj.AddMember("t", s.timestamp, a);
        arr.PushBack(obj, a);
    }
    d.AddMember("type", "imu_data", a);
    d.AddMember("source", "raw", a);
    d.AddMember("hasIMU", true, a);
    d.AddMember("samples", arr, a);

    // 添加校准状态信息
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        const char* stateStr = "idle";
        switch (m_gyroCalibrationState) {
            case GyroCalibrationState::Idle:       stateStr = "idle"; break;
            case GyroCalibrationState::Preparing:  stateStr = "preparing"; break;
            case GyroCalibrationState::Collecting: stateStr = "collecting"; break;
            case GyroCalibrationState::Completed:  stateStr = "completed"; break;
            case GyroCalibrationState::Failed:     stateStr = "failed"; break;
        }

        Value calibStatus(kObjectType);
        calibStatus.AddMember("state", Value(stateStr, a), a);

        // 进度
        float progress = 0.0f;
        if (m_gyroCalibrationState == GyroCalibrationState::Collecting && m_calibrationDurationMs > 0) {
            uint64_t elapsed = GetTimestampUs() - m_calibrationStartTime;
            progress = std::min(1.0f, static_cast<float>(elapsed) / (m_calibrationDurationMs * 1000.0f));
        } else if (m_gyroCalibrationState == GyroCalibrationState::Completed ||
                   m_gyroCalibrationState == GyroCalibrationState::Failed) {
            progress = 1.0f;
        }
        calibStatus.AddMember("progress", progress, a);

        // 零偏值
        if (m_calibrationTimestamp > 0) {
            calibStatus.AddMember("biasX", m_calibrationResultBiasX, a);
            calibStatus.AddMember("biasY", m_calibrationResultBiasY, a);
            calibStatus.AddMember("biasZ", m_calibrationResultBiasZ, a);
            calibStatus.AddMember("timestamp", m_calibrationTimestamp, a);
        }

        d.AddMember("calibrationStatus", calibStatus, a);
    }

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

// ─── 重置 IMU 姿态融合滤波器 ───
void GamepadHID::ResetIMUFusion() {
    m_ahrs.ResetOrientation();
    // 同时清空缓冲区，避免用历史旧数据干扰新一轮滤波器的收敛。
    std::lock_guard<std::mutex> lock(m_mutex);
    m_imuBuffer.clear();
}

// ─── 陀螺仪校准实现 ───

void GamepadHID::StartGyroCalibration(int durationMs) {
    if (!m_hasIMU) return;

    std::lock_guard<std::mutex> lock(m_mutex);
    m_gyroCalibrationState = GyroCalibrationState::Collecting;
    m_calibrationStartTime = GetTimestampUs();
    m_calibrationDurationMs = durationMs;
    m_calibrationSampleCount = 0;

    // 启动 AHRS 的手动校准
    m_ahrs.StartManualCalibration();
}

void GamepadHID::CancelGyroCalibration() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_gyroCalibrationState = GyroCalibrationState::Idle;
    m_ahrs.CancelManualCalibration();
}

void GamepadHID::ResetGyroBias() {
    if (!m_hasIMU) return;

    // 清除零偏
    m_ahrs.SetGyroBias(0.0f, 0.0f, 0.0f);

    // 从配置文件中删除
    std::string deviceId = std::to_string(m_vendorId) + ":" + std::to_string(m_productId);
    SettingsManager::Get().ClearGyroBias(deviceId);

    std::lock_guard<std::mutex> lock(m_mutex);
    m_calibrationResultBiasX = 0.0f;
    m_calibrationResultBiasY = 0.0f;
    m_calibrationResultBiasZ = 0.0f;
    m_calibrationTimestamp = 0;
}

std::string GamepadHID::GetGyroCalibrationStatusJSON() {
    using namespace rapidjson;
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    std::lock_guard<std::mutex> lock(m_mutex);

    // 状态字符串
    const char* stateStr = "idle";
    switch (m_gyroCalibrationState) {
        case GyroCalibrationState::Idle:       stateStr = "idle"; break;
        case GyroCalibrationState::Preparing:  stateStr = "preparing"; break;
        case GyroCalibrationState::Collecting: stateStr = "collecting"; break;
        case GyroCalibrationState::Completed:  stateStr = "completed"; break;
        case GyroCalibrationState::Failed:     stateStr = "failed"; break;
    }
    d.AddMember("state", Value(stateStr, a), a);

    // 进度
    float progress = 0.0f;
    if (m_gyroCalibrationState == GyroCalibrationState::Collecting && m_calibrationDurationMs > 0) {
        uint64_t elapsed = GetTimestampUs() - m_calibrationStartTime;
        progress = std::min(1.0f, static_cast<float>(elapsed) / (m_calibrationDurationMs * 1000.0f));
    } else if (m_gyroCalibrationState == GyroCalibrationState::Completed) {
        progress = 1.0f;
    }
    d.AddMember("progress", progress, a);

    // 零偏值（校准完成后）
    if (m_gyroCalibrationState == GyroCalibrationState::Completed || m_calibrationTimestamp > 0) {
        d.AddMember("biasX", m_calibrationResultBiasX, a);
        d.AddMember("biasY", m_calibrationResultBiasY, a);
        d.AddMember("biasZ", m_calibrationResultBiasZ, a);
        d.AddMember("timestamp", m_calibrationTimestamp, a);
    }

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

double GamepadHID::CalcReportRate() const {
    return m_cachedReportRate;
}

std::string GamepadHID::GetDeviceInfoJSON() const {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("vid",          (int)m_vendorId,  a);
    d.AddMember("pid",          (int)m_productId, a);
    d.AddMember("productName",  Value(GetName().c_str(), a), a);
    d.AddMember("manufacturer", "(Standard HID)", a);
    d.AddMember("version",      0,                a);
    
    std::string protocolStr = "HID";
    d.AddMember("protocol",     Value(protocolStr.c_str(), a), a);
    
    d.AddMember("connectionType", Value(m_connectionType.c_str(), a), a);
    d.AddMember("controllerFamily", Value(m_controllerFamily.c_str(), a), a);
    d.AddMember("isPairedXInput",      (m_xinputIndex != -1), a);
    d.AddMember("isGInputIG",          m_isGInputIG, a);
    d.AddMember("isXInputIG",          m_isXInputIG, a);

    Value hi(kObjectType);
    hi.AddMember("usagePage",                (int)m_usagePage,                          a);
    hi.AddMember("usage",                    (int)m_usage,                              a);
    hi.AddMember("inputReportByteLength",    (int)m_caps.InputReportByteLength,         a);
    hi.AddMember("outputReportByteLength",   (int)m_caps.OutputReportByteLength,        a);
    hi.AddMember("featureReportByteLength",  (int)m_caps.FeatureReportByteLength,       a);
    hi.AddMember("numberLinkCollectionNodes",(int)m_caps.NumberLinkCollectionNodes,     a);
    hi.AddMember("numberInputButtonCaps",    (int)m_caps.NumberInputButtonCaps,         a);
    hi.AddMember("numberInputValueCaps",     (int)m_caps.NumberInputValueCaps,          a);
    hi.AddMember("numberOutputButtonCaps",   (int)m_caps.NumberOutputButtonCaps,        a);
    hi.AddMember("numberOutputValueCaps",    (int)m_caps.NumberOutputValueCaps,         a);
    hi.AddMember("numberFeatureButtonCaps",  (int)m_caps.NumberFeatureButtonCaps,       a);
    hi.AddMember("numberFeatureValueCaps",   (int)m_caps.NumberFeatureValueCaps,        a);
    d.AddMember("hidInfo", hi, a);

    // Steam Input 控制器类型注解（有值时才注入）
    if (SteamService().IsAvailable()) {
        const auto se = SteamService().FindByVidPid(static_cast<uint16_t>(m_vendorId), static_cast<uint16_t>(m_productId));
        if (se.IsValid()) {
            d.AddMember("steamType", Value(se.typeName.c_str(), a), a);
        }
    }

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

double GamepadHID::CalcJitter() const {
    return m_cachedJitter;
}

// ─── 获取设备展示名称 ───
std::string GamepadHID::GetName() const {
    // 优先级策略：
    // 1. 数据库自定义覆盖 (DeviceDatabase Override)
    // 2. 操作系统驱动层名称 (FriendlyName)
    // 3. 映射配置中的解析名称 (Profile Name)
    // 4. 固定兜底名称 "Unknown"
    const std::string& baseName = !m_dbNameOverride.empty() ? m_dbNameOverride
                                  : !m_driverFriendlyName.empty() ? m_driverFriendlyName
                                  : (m_profile ? m_profile->name : "Unknown");
    char buf[192];
    snprintf(buf, sizeof(buf), "%s (VID:%04X PID:%04X)",
             baseName.c_str(), m_vendorId, m_productId);
    return std::string(buf);
}

bool GamepadHID::HasProfile() const {
    return m_profile && m_layoutType != "generic";
}

std::string GamepadHID::GetDevicePath() const {
    if (m_devicePath.empty()) return "";
    int size_needed = WideCharToMultiByte(CP_UTF8, 0, m_devicePath.c_str(), (int)m_devicePath.length(), NULL, 0, NULL, NULL);
    std::string str(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, m_devicePath.c_str(), (int)m_devicePath.length(), &str[0], size_needed, NULL, NULL);
    return str;
}

static std::string WcsToUtf8(const WCHAR* w) {
    if (!w || !w[0]) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

// ─── 枚举共享同一 Container ID 的设备管理器节点 ───
// 通过 CM_Get_Device_ID_ListW 深度遍历系统所有设备实例（包括离线/幽灵节点）。
// 这有助于诊断控制器在 Windows 驱动层是如何被识别和堆叠的。
static rapidjson::Value EnumContainerNodes(GUID containerId, rapidjson::Document::AllocatorType& a) {
    using namespace rapidjson;
    Value nodes(kArrayType);
    if (containerId == GUID_NULL) return nodes;

    // 获取系统所有设备实例 ID 列表的总长度
    ULONG listSize = 0;
    if (CM_Get_Device_ID_List_SizeW(&listSize, nullptr, CM_GETIDLIST_FILTER_NONE) != CR_SUCCESS || listSize == 0)
        return nodes;

    std::vector<WCHAR> idList(listSize);
    if (CM_Get_Device_ID_ListW(nullptr, idList.data(), listSize, CM_GETIDLIST_FILTER_NONE) != CR_SUCCESS)
        return nodes;

    // 遍历双 NULL 结尾的 MULTI_SZ 字符串列表
    for (const WCHAR* p = idList.data(); *p; p += wcslen(p) + 1) {
        DEVINST devInst = 0;
        // 查找包含“幽灵节点（离线设备）”在内的所有实例，以获取完整的硬件拓扑镜像
        if (CM_Locate_DevNodeW(&devInst, const_cast<WCHAR*>(p), CM_LOCATE_DEVNODE_PHANTOM) != CR_SUCCESS)
            continue;

        // 检查该节点的 Container ID 是否与当前手柄匹配
        GUID nodeContainer = GUID_NULL;
        DEVPROPTYPE pt;
        ULONG sz = sizeof(GUID);
        if (CM_Get_DevNode_PropertyW(devInst, &DEVPKEY_Device_ContainerId, &pt,
                (PBYTE)&nodeContainer, &sz, 0) != CR_SUCCESS)
            continue;
        if (nodeContainer != containerId)
            continue;

        // ── 此节点属于该物理手柄 —— 收集其关键属性 ──
        Value node(kObjectType);

        // 实例通路 ID (如 "USB\VID_045E&PID_02EA\5&3c3b4e1&0&1")
        node.AddMember("instanceId", Value(WcsToUtf8(p).c_str(), a), a);

        // 属性读取辅助函数
        auto readStr = [&](const DEVPROPKEY& key) -> std::string {
            DEVPROPTYPE t;
            WCHAR buf[512] = {};
            ULONG len = sizeof(buf);
            if (CM_Get_DevNode_PropertyW(devInst, &key, &t, (PBYTE)buf, &len, 0) == CR_SUCCESS)
                return WcsToUtf8(buf);
            return {};
        };

        // 将 MULTI_SZ 属性转为 JSON 数组
        auto readMultiSz = [&](const DEVPROPKEY& key) -> Value {
            Value arr(kArrayType);
            DEVPROPTYPE t;
            WCHAR buf[2048] = {};
            ULONG len = sizeof(buf);
            if (CM_Get_DevNode_PropertyW(devInst, &key, &t, (PBYTE)buf, &len, 0) == CR_SUCCESS) {
                for (const WCHAR* q = buf; *q; q += wcslen(q) + 1) {
                    std::string s = WcsToUtf8(q);
                    if (!s.empty()) arr.PushBack(Value(s.c_str(), a), a);
                }
            }
            return arr;
        };

        // 获取 GUID 类型的属性并转为字符串
        auto readGuidStr = [&](const DEVPROPKEY& key) -> std::string {
            DEVPROPTYPE t;
            GUID g = GUID_NULL;
            ULONG len = sizeof(GUID);
            if (CM_Get_DevNode_PropertyW(devInst, &key, &t, (PBYTE)&g, &len, 0) == CR_SUCCESS) {
                WCHAR w[64] = {};
                StringFromGUID2(g, w, 64);
                return WcsToUtf8(w);
            }
            return {};
        };

        node.AddMember("friendlyName",  Value(readStr(DEVPKEY_Device_FriendlyName).c_str(), a), a);
        node.AddMember("deviceDesc",    Value(readStr(DEVPKEY_Device_DeviceDesc).c_str(),   a), a);
        node.AddMember("className",     Value(readStr(DEVPKEY_Device_Class).c_str(),        a), a);
        node.AddMember("classGuid",     Value(readGuidStr(DEVPKEY_Device_ClassGuid).c_str(), a), a);
        node.AddMember("service",       Value(readStr(DEVPKEY_Device_Service).c_str(),      a), a);
        node.AddMember("driver",        Value(readStr(DEVPKEY_Device_Driver).c_str(),       a), a);
        node.AddMember("driverVersion", Value(readStr(DEVPKEY_Device_DriverVersion).c_str(), a), a);
        node.AddMember("driverProvider", Value(readStr(DEVPKEY_Device_DriverProvider).c_str(), a), a);
        node.AddMember("driverInfPath", Value(readStr(DEVPKEY_Device_DriverInfPath).c_str(), a), a);
        node.AddMember("locationInfo",  Value(readStr(DEVPKEY_Device_LocationInfo).c_str(), a), a);
        node.AddMember("hardwareIds",   readMultiSz(DEVPKEY_Device_HardwareIds), a);
        node.AddMember("compatibleIds", readMultiSz(DEVPKEY_Device_CompatibleIds), a);

        // 设备状态获取：读取 DN_* 标志和系统问题代码（0 代表运行正常）
        ULONG status = 0, problem = 0;
        CM_Get_DevNode_Status(&status, &problem, devInst, 0);
        char statusHex[12];
        snprintf(statusHex, sizeof(statusHex), "0x%08X", status);
        node.AddMember("devNodeStatus", Value(statusHex, a), a);
        node.AddMember("problemCode",   (int)problem, a);
        // DN_STARTED (0x00000008): 节点已被 PnP 管理器成功启动
        node.AddMember("isPresent",     (bool)(status & 0x00000008u), a);

        nodes.PushBack(node, a);
    }
    return nodes;
}

std::string GamepadHID::GetDebugReportJSON() const {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    // ─── 第 1 节：设备身份标识 ───
    // 本节提供设备的供应商 ID (VID)、产品 ID (PID)、设备路径以及驱动层报告的名称和硬件 ID。
    // 这些信息是设备在系统中的唯一标识，也是匹配数据库配置和驱动的基础。
    char vidStr[8], pidStr[8];
    snprintf(vidStr, sizeof(vidStr), "0x%04X", m_vendorId);
    snprintf(pidStr, sizeof(pidStr), "0x%04X", m_productId);
    d.AddMember("vid_hex",  Value(vidStr, a), a);
    d.AddMember("pid_hex",  Value(pidStr, a), a);
    d.AddMember("vid",      (int)m_vendorId,  a);
    d.AddMember("pid",      (int)m_productId, a);
    d.AddMember("devicePath", Value(GetDevicePath().c_str(), a), a);

    // 驱动层身份信息（来自 Windows 设备管理器 / SetupAPI）
    d.AddMember("driverFriendlyName", Value(m_driverFriendlyName.c_str(), a), a);
    d.AddMember("driverHardwareId",   Value(m_driverHardwareId.c_str(), a), a);
    d.AddMember("driverDescription",  Value(m_driverDescription.c_str(), a), a);

    // 容器 ID (GUID 字符串)
    WCHAR guidW[64] = {};
    char guidStr[64] = "(none)";
    if (m_containerId != GUID_NULL) {
        StringFromGUID2(m_containerId, guidW, 64);
        WideCharToMultiByte(CP_UTF8, 0, guidW, -1, guidStr, sizeof(guidStr), nullptr, nullptr);
    }
    d.AddMember("containerIdStr", Value(guidStr, a), a);
    d.AddMember("isXInputIG",     m_isXInputIG, a);
    d.AddMember("isGInputIG",     m_isGInputIG, a);
    d.AddMember("connectionType", Value(m_connectionType.c_str(), a), a);
    d.AddMember("controllerFamily", Value(m_controllerFamily.c_str(), a), a);

    // ─── 第 2 节：映射配置记录 ───
    // 本节展示当前设备匹配到的映射配置 (Profile) 信息，包括名称、
    // 轴索引匹配模式以及 Hat 开关的基准值。这些是决定设备输入如何被解析的关键。
    std::string profileName = m_profile ? m_profile->name : "None";
    d.AddMember("matchedProfile",    Value(profileName.c_str(), a), a);
    d.AddMember("matchByAxisIndex",  m_profile ? m_profile->matchByAxisIndex : false, a);
    d.AddMember("hatBase", m_hatBase == HatBase::OneBased ? Value("OneBased", a) : Value("ZeroBased", a), a);

    // ─── 第 3 节：HID Caps (能力集摘要) ───
    // 概述 HID 设备的能力集，包括 Usage Page、Usage、报告长度和不同类型能力 (Button/Value/LinkCollection) 的数量。
    // 这是 HID 设备报告数据结构的基础。
    Value hi(kObjectType);
    hi.AddMember("usagePage",                (int)m_usagePage,                      a);
    hi.AddMember("usage",                    (int)m_usage,                          a);
    hi.AddMember("inputReportByteLength",    (int)m_caps.InputReportByteLength,     a);
    hi.AddMember("outputReportByteLength",   (int)m_caps.OutputReportByteLength,    a);
    hi.AddMember("featureReportByteLength",  (int)m_caps.FeatureReportByteLength,   a);
    hi.AddMember("numberInputButtonCaps",    (int)m_caps.NumberInputButtonCaps,     a);
    hi.AddMember("numberInputValueCaps",     (int)m_caps.NumberInputValueCaps,      a);
    hi.AddMember("numberLinkCollectionNodes",(int)m_caps.NumberLinkCollectionNodes, a);
    d.AddMember("hidCaps", hi, a);

    // ─── 第 4 节：数值能力详情 (Value Caps) ───
    // 本节展示每个轴的物理参数，包括 Report ID 和链路集合 (LinkCollection) 关系。
    // 详细描述了 HID 设备上所有模拟量（如摇杆、扳机）的原始数据范围和报告结构。
    Value valueCaps(kArrayType);
    USHORT numVC = m_caps.NumberInputValueCaps;
    if (numVC > 0) {
        std::vector<HIDP_VALUE_CAPS> rawVC(numVC);
        if (HidP_GetValueCaps(HidP_Input, rawVC.data(), &numVC, m_preparsedData) == HIDP_STATUS_SUCCESS) {
            for (USHORT i = 0; i < numVC; i++) {
                Value cap(kObjectType);
                USAGE usageMin = rawVC[i].IsRange ? rawVC[i].Range.UsageMin : rawVC[i].NotRange.Usage;
                USAGE usageMax = rawVC[i].IsRange ? rawVC[i].Range.UsageMax : rawVC[i].NotRange.Usage;
                cap.AddMember("usagePage",      (int)rawVC[i].UsagePage,   a);
                cap.AddMember("usageMin",       (int)usageMin,             a);
                cap.AddMember("usageMax",       (int)usageMax,             a);
                cap.AddMember("isRange",        (bool)rawVC[i].IsRange,    a);
                cap.AddMember("logMin",         (int)rawVC[i].LogicalMin,  a);
                cap.AddMember("logMax",         (int)rawVC[i].LogicalMax,  a);
                cap.AddMember("bitSize",        (int)rawVC[i].BitSize,     a);
                cap.AddMember("reportCount",    (int)rawVC[i].ReportCount, a);
                cap.AddMember("reportId",       (int)rawVC[i].ReportID,    a);
                cap.AddMember("linkCollection", (int)rawVC[i].LinkCollection, a);
                valueCaps.PushBack(cap, a);
            }
        }
    }
    d.AddMember("valueCaps", valueCaps, a);

    // ─── 第 5 节：按钮能力详情 (Button Caps) ───
    // 详细描述了 HID 设备上所有按钮的原始数据范围和报告结构，包括 Usage Page、Usage 和 Report ID。
    Value buttonCaps(kArrayType);
    USHORT numBC = m_caps.NumberInputButtonCaps;
    if (numBC > 0) {
        std::vector<HIDP_BUTTON_CAPS> rawBC(numBC);
        if (HidP_GetButtonCaps(HidP_Input, rawBC.data(), &numBC, m_preparsedData) == HIDP_STATUS_SUCCESS) {
            for (USHORT i = 0; i < numBC; i++) {
                Value cap(kObjectType);
                USAGE uMin = rawBC[i].IsRange ? rawBC[i].Range.UsageMin : rawBC[i].NotRange.Usage;
                USAGE uMax = rawBC[i].IsRange ? rawBC[i].Range.UsageMax : rawBC[i].NotRange.Usage;
                cap.AddMember("usagePage",      (int)rawBC[i].UsagePage, a);
                cap.AddMember("usageMin",       (int)uMin, a);
                cap.AddMember("usageMax",       (int)uMax, a);
                cap.AddMember("count",          (int)(uMax - uMin + 1), a);
                cap.AddMember("reportId",       (int)rawBC[i].ReportID, a);
                cap.AddMember("linkCollection", (int)rawBC[i].LinkCollection, a);
                buttonCaps.PushBack(cap, a);
            }
        }
    }
    d.AddMember("buttonCaps", buttonCaps, a);

    // ─── 第 6 节：Profile 轴映射详情 ───
    // 展示当前 Profile 中定义的轴映射规则，包括每个轴的 HID Usage、映射到的角色 (如左摇杆X轴) 和是否反向。
    // 这是将原始 HID 轴数据转换为标准化控制器输入的核心逻辑。
    Value profileAxes(kArrayType);
    if (m_profile) {
        for (const auto& am : m_profile->axes) {
            Value entry(kObjectType);
            entry.AddMember("usage", (int)am.usage, a);
            const char* roleName = "Unknown";
            switch (am.role) {
                case AxisRole::LeftStickX:      roleName = "LeftStickX";      break;
                case AxisRole::LeftStickY:      roleName = "LeftStickY";      break;
                case AxisRole::RightStickX:     roleName = "RightStickX";     break;
                case AxisRole::RightStickY:     roleName = "RightStickY";     break;
                case AxisRole::TriggerLeft:     roleName = "TriggerLeft";     break;
                case AxisRole::TriggerRight:    roleName = "TriggerRight";    break;
                case AxisRole::TriggerCombined: roleName = "TriggerCombined"; break;
                case AxisRole::Ignored:         roleName = "Ignored";         break;
            }
            entry.AddMember("role",     Value(roleName, a), a);
            entry.AddMember("inverted", am.isInverted, a);
            profileAxes.PushBack(entry, a);
        }
    }
    d.AddMember("profileAxes", profileAxes, a);

    // ─── 第 7 节：实时轴快照 ───
    // 提供当前设备所有轴的实时数据，包括原始值、逻辑最小值/最大值、位大小和归一化后的值。
    // 用于观察轴输入是否正常工作及其范围。
    Value currentAxes(kArrayType);
    for (const auto& dbg : m_debugAxes) {
        Value entry(kObjectType);
        entry.AddMember("page",  (int)dbg.usagePage,    a);
        entry.AddMember("usage", (int)dbg.usage,        a);
        entry.AddMember("raw",   (uint64_t)dbg.rawValue, a);
        entry.AddMember("min",   (int)dbg.logMin,       a);
        entry.AddMember("max",   (int)dbg.logMax,       a);
        entry.AddMember("bits",  (int)dbg.bitSize,      a);
        entry.AddMember("norm",  dbg.normalized,        a);
        currentAxes.PushBack(entry, a);
    }
    d.AddMember("currentAxes", currentAxes, a);

    // ─── 第 8 节：XInput 配对比对 ───
    // 本节用于深度诊断“HID 已检测到但 XInput 扳机失效”的问题反馈。
    // 详细说明了设备是否与 XInput 配对、XInput 扳机是否可用、扳机数据来源以及配对方法。
    {
        // 推断当前的触发源，以便分析配对逻辑
        const char* triggerSource = "none";
        if (m_hasXInputTriggers) {
            triggerSource = "xinput";
        } else {
            // 检查配置是否使用了组合扳机轴（Xbox 360 HID 的原生缺陷，导致无法物理独立操作）
            bool hasCombined = false;
            if (m_profile) {
                for (const auto& am : m_profile->axes) {
                    if (am.role == AxisRole::TriggerCombined) { hasCombined = true; break; }
                }
            }
            if (hasCombined) {
                triggerSource = "hid_combined"; // 同时按下会导致数值抵消
            } else {
                bool hasLT = false, hasRT = false;
                if (m_profile) {
                    for (const auto& am : m_profile->axes) {
                        if (am.role == AxisRole::TriggerLeft)  hasLT = true;
                        if (am.role == AxisRole::TriggerRight) hasRT = true;
                    }
                }
                triggerSource = (hasLT || hasRT) ? "hid_separate" : "none";
            }
        }

        Value xip(kObjectType);
        xip.AddMember("pairedXInputSlot",  m_xinputIndex, a);
        xip.AddMember("resolvedXInputSlot", GetResolvedXInputIndex(), a);
        xip.AddMember("hasXInputTriggers", m_hasXInputTriggers, a);
        xip.AddMember("triggerSource",     Value(triggerSource, a), a);
        xip.AddMember("xinputTriggerLT",   (int)m_xinputTriggerLT, a);
        xip.AddMember("xinputTriggerRT",   (int)m_xinputTriggerRT, a);
        xip.AddMember("pairingMethod",     Value(m_xcPairingMethod.empty() ? "None" : m_xcPairingMethod.c_str(), a), a);
        d.AddMember("xinputDiag", xip, a);
    }

    // ─── 第 9 节：GameInput 诊断 ───
    // 诊断设备与 GameInput API 的集成状态。如果设备被 GameInput 识别，
    // 则会显示 GameInput 报告的最新控制器状态，用于比对数据同步情况。
    {
        Value gip(kObjectType);
        gip.AddMember("isGInputIG", m_isGInputIG, a);
        if (m_isGInputIG && m_containerId != GUID_NULL) {
            GameInput::v3::GameInputGamepadState gi = {};
            // 读取由于配对成功的 GameInput 侧状态，用于校验两端数据是否同步
            if (GameInputHelper::Instance().GetGamepadState(m_containerId, gi)) {
                Value st(kObjectType);
                st.AddMember("lt", gi.leftTrigger, a);
                st.AddMember("rt", gi.rightTrigger, a);
                st.AddMember("lx", gi.leftThumbstickX, a);
                st.AddMember("ly", gi.leftThumbstickY, a);
                st.AddMember("rx", gi.rightThumbstickX, a);
                st.AddMember("ry", gi.rightThumbstickY, a);
                char btnHex[12];
                snprintf(btnHex, sizeof(btnHex), "0x%08X", (unsigned)gi.buttons);
                st.AddMember("buttonsHex", Value(btnHex, a), a);
                gip.AddMember("lastReading", st, a);
            }
        }
        d.AddMember("gameInputDiag", gip, a);
    }

    // ─── 第 10 节：运行快照 ───
    // 提供设备在运行时的一些关键指标和状态，如回报率、抖动、延迟、缓冲区大小、
    // 按钮状态、直接轮询活动状态以及 HID 写入句柄是否打开。
    // 此外，还包括协议处理器的初始化状态，这对于振动/灯光指令的多协议切换逻辑至关重要。
    // 如果 m_protocolHandler 存在且已初始化，则优先通过它发送指令；否则，尝试通过 XInput 发送。
    {
        char btnsHex[12];
        snprintf(btnsHex, sizeof(btnsHex), "0x%04X", m_buttons);

        Value rt(kObjectType);
        rt.AddMember("reportRateHz",      m_cachedReportRate, a);
        rt.AddMember("jitterMs",           m_cachedJitter, a);
        rt.AddMember("latencyMs",          m_cachedLatency, a);
        rt.AddMember("timestampQueueSize", (int)m_timestamps.size(), a);
        rt.AddMember("stickBufferSize",    (int)m_leftBuffer.size(), a);
        rt.AddMember("triggerL",           m_triggerL, a);
        rt.AddMember("triggerR",           m_triggerR, a);
        rt.AddMember("buttonsHex",         Value(btnsHex, a), a);
        rt.AddMember("directPollActive",   m_directPollActive.load(), a);
        rt.AddMember("directPollHasRecentData", HasRecentDirectPollData(500), a);
        rt.AddMember("hidWriteHandleOpen", (m_hidWriteHandle != INVALID_HANDLE_VALUE), a);
        if (m_protocolHandler) {
            rt.AddMember("protocolInitialized", m_protocolHandler->IsInitialized(), a);
        }

        // 系统时间戳（ISO-8601 本地时间）
        SYSTEMTIME st = {};
        GetLocalTime(&st);
        char ts[64];
        snprintf(ts, sizeof(ts), "%04d-%02d-%02dT%02d:%02d:%02d.%03d",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        rt.AddMember("reportTimestamp", Value(ts, a), a);

        d.AddMember("runtimeSnapshot", rt, a);
    }

    // 第 11 节：枚举同一物理设备（相同容器 ID）的全部设备管理器节点（含离线幽灵节点）
    d.AddMember("relatedNodes", EnumContainerNodes(m_containerId, a), a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

void GamepadHID::CacheHidMonitorStaticDescriptors() {
    auto loadValueCaps = [&](HIDP_REPORT_TYPE type, USHORT count, std::vector<HIDP_VALUE_CAPS>& out) {
        out.clear();
        if (count == 0) return;
        out.resize(count);
        USHORT actual = count;
        if (HidP_GetValueCaps(type, out.data(), &actual, m_preparsedData) != HIDP_STATUS_SUCCESS) {
            out.clear();
            return;
        }
        out.resize(actual);
    };

    auto loadButtonCaps = [&](HIDP_REPORT_TYPE type, USHORT count, std::vector<HIDP_BUTTON_CAPS>& out) {
        out.clear();
        if (count == 0) return;
        out.resize(count);
        USHORT actual = count;
        if (HidP_GetButtonCaps(type, out.data(), &actual, m_preparsedData) != HIDP_STATUS_SUCCESS) {
            out.clear();
            return;
        }
        out.resize(actual);
    };

    loadValueCaps(HidP_Input, m_caps.NumberInputValueCaps, m_hidMonitorDescriptorCache.inputValueCaps);
    loadValueCaps(HidP_Output, m_caps.NumberOutputValueCaps, m_hidMonitorDescriptorCache.outputValueCaps);
    loadValueCaps(HidP_Feature, m_caps.NumberFeatureValueCaps, m_hidMonitorDescriptorCache.featureValueCaps);

    loadButtonCaps(HidP_Input, m_caps.NumberInputButtonCaps, m_hidMonitorDescriptorCache.inputButtonCaps);
    loadButtonCaps(HidP_Output, m_caps.NumberOutputButtonCaps, m_hidMonitorDescriptorCache.outputButtonCaps);
    loadButtonCaps(HidP_Feature, m_caps.NumberFeatureButtonCaps, m_hidMonitorDescriptorCache.featureButtonCaps);

    m_hidMonitorDescriptorCache.linkCollections.clear();
    if (m_caps.NumberLinkCollectionNodes > 0) {
        m_hidMonitorDescriptorCache.linkCollections.resize(m_caps.NumberLinkCollectionNodes);
        ULONG actual = m_caps.NumberLinkCollectionNodes;
        if (HidP_GetLinkCollectionNodes(
                m_hidMonitorDescriptorCache.linkCollections.data(),
                &actual,
                m_preparsedData) == HIDP_STATUS_SUCCESS) {
            m_hidMonitorDescriptorCache.linkCollections.resize(actual);
        } else {
            m_hidMonitorDescriptorCache.linkCollections.clear();
        }
    }
}

bool GamepadHID::LoadReportDescriptorBytes(std::vector<uint8_t>& bytes, std::string& error) const {
    bytes.clear();
    error.clear();
    error = "Raw report descriptor IOCTL is not available in the current build; showing preparsed data instead.";
    return false;
}

bool GamepadHID::LoadPhysicalDescriptorBytes(std::vector<uint8_t>& bytes, std::string& error) const {
    bytes.clear();
    error = "Physical descriptor probing is not implemented for this device path.";
    return false;
}

void GamepadHID::EnsureHidMonitorHeavyDescriptorsLoaded() const {
    auto& cache = const_cast<HidMonitorDescriptorCache&>(m_hidMonitorDescriptorCache);
    if (!cache.reportDescriptorLoaded) {
        cache.reportDescriptorLoaded = true;
        cache.reportDescriptorBytes.clear();
        cache.reportDescriptorError.clear();
        LoadReportDescriptorBytes(cache.reportDescriptorBytes, cache.reportDescriptorError);
    }
    if (!cache.physicalDescriptorLoaded) {
        cache.physicalDescriptorLoaded = true;
        cache.physicalDescriptorBytes.clear();
        cache.physicalDescriptorError.clear();
        LoadPhysicalDescriptorBytes(cache.physicalDescriptorBytes, cache.physicalDescriptorError);
    }
}

std::string GamepadHID::BuildHidMonitorSnapshotJSONLocked() const {
    EnsureHidMonitorHeavyDescriptorsLoaded();

    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    auto usageToJson = [&](const std::vector<USAGE>& usages) {
        Value arr(kArrayType);
        for (USAGE usage : usages) {
            arr.PushBack((int)usage, a);
        }
        return arr;
    };

    auto addBytes = [&](Value& parent, const char* key, const std::vector<uint8_t>& bytes) {
        Value obj(kObjectType);
        obj.AddMember("byteLength", (int)bytes.size(), a);
        obj.AddMember("hex", Value(BytesToHexString(bytes.data(), bytes.size()).c_str(), a), a);
        Value arr(kArrayType);
        for (uint8_t b : bytes) {
            arr.PushBack((int)b, a);
        }
        obj.AddMember("bytes", arr, a);
        Value keyValue(key, a);
        parent.AddMember(keyValue.Move(), obj, a);
    };

    auto serializeValueCaps = [&](const std::vector<HIDP_VALUE_CAPS>& caps) {
        Value arr(kArrayType);
        for (const auto& cap : caps) {
            Value item(kObjectType);
            const USAGE usageMin = cap.IsRange ? cap.Range.UsageMin : cap.NotRange.Usage;
            const USAGE usageMax = cap.IsRange ? cap.Range.UsageMax : cap.NotRange.Usage;
            item.AddMember("usagePage", (int)cap.UsagePage, a);
            item.AddMember("usageMin", (int)usageMin, a);
            item.AddMember("usageMax", (int)usageMax, a);
            item.AddMember("reportId", (int)cap.ReportID, a);
            item.AddMember("reportCount", (int)cap.ReportCount, a);
            item.AddMember("bitSize", (int)cap.BitSize, a);
            item.AddMember("logicalMin", (int)cap.LogicalMin, a);
            item.AddMember("logicalMax", (int)cap.LogicalMax, a);
            item.AddMember("physicalMin", (int)cap.PhysicalMin, a);
            item.AddMember("physicalMax", (int)cap.PhysicalMax, a);
            item.AddMember("linkCollection", (int)cap.LinkCollection, a);
            item.AddMember("isRange", cap.IsRange != 0, a);
            arr.PushBack(item, a);
        }
        return arr;
    };

    auto serializeButtonCaps = [&](const std::vector<HIDP_BUTTON_CAPS>& caps) {
        Value arr(kArrayType);
        for (const auto& cap : caps) {
            Value item(kObjectType);
            const USAGE usageMin = cap.IsRange ? cap.Range.UsageMin : cap.NotRange.Usage;
            const USAGE usageMax = cap.IsRange ? cap.Range.UsageMax : cap.NotRange.Usage;
            item.AddMember("usagePage", (int)cap.UsagePage, a);
            item.AddMember("usageMin", (int)usageMin, a);
            item.AddMember("usageMax", (int)usageMax, a);
            item.AddMember("reportId", (int)cap.ReportID, a);
            item.AddMember("linkCollection", (int)cap.LinkCollection, a);
            item.AddMember("isRange", cap.IsRange != 0, a);
            arr.PushBack(item, a);
        }
        return arr;
    };

    Value device(kObjectType);
    device.AddMember("name", Value(GetName().c_str(), a), a);
    device.AddMember("protocol", Value(GetProtocolString().c_str(), a), a);
    device.AddMember("connectionType", Value(m_connectionType.c_str(), a), a);
    device.AddMember("controllerFamily", Value(m_controllerFamily.c_str(), a), a);
    device.AddMember("dataSource", Value(DataSourceToString(GetDataSource()), a), a);
    device.AddMember("vendorId", (int)m_vendorId, a);
    device.AddMember("productId", (int)m_productId, a);
    device.AddMember("devicePath", Value(GetDevicePath().c_str(), a), a);
    device.AddMember("usagePage", (int)m_usagePage, a);
    device.AddMember("usage", (int)m_usage, a);
    device.AddMember("inputReportByteLength", (int)m_caps.InputReportByteLength, a);
    device.AddMember("outputReportByteLength", (int)m_caps.OutputReportByteLength, a);
    device.AddMember("featureReportByteLength", (int)m_caps.FeatureReportByteLength, a);
    d.AddMember("device", device, a);

    Value runtime(kObjectType);
    runtime.AddMember("timestampUs", (uint64_t)m_lastInputReportTimestamp, a);
    runtime.AddMember("reportId", (int)m_lastInputReportId, a);
    runtime.AddMember("reportRateHz", m_cachedReportRate, a);
    runtime.AddMember("jitterMs", m_cachedJitter, a);
    runtime.AddMember("latencyMs", m_cachedLatency, a);
    runtime.AddMember("buttons", (uint64_t)m_buttons, a);
    char btnHex[12];
    snprintf(btnHex, sizeof(btnHex), "0x%08X", (unsigned)m_buttons);
    runtime.AddMember("buttonsHex", Value(btnHex, a), a);
    runtime.AddMember("triggerL", (int)std::round(m_triggerL * 255.0f), a);
    runtime.AddMember("triggerR", (int)std::round(m_triggerR * 255.0f), a);
    runtime.AddMember("leftStickX", m_lastLX, a);
    runtime.AddMember("leftStickY", m_lastLY, a);
    runtime.AddMember("rightStickX", m_lastRX, a);
    runtime.AddMember("rightStickY", m_lastRY, a);
    runtime.AddMember("hatAvailable", m_lastHatValid, a);
    runtime.AddMember("hatValue", (int)m_lastHatValue, a);
    runtime.AddMember("hasProtocolHandler", m_protocolHandler != nullptr, a);
    runtime.AddMember("protocolName", Value(m_protocolHandler ? m_protocolHandler->GetProtocolName().c_str() : "Generic HID", a), a);
    d.AddMember("runtime", runtime, a);

    Value rawReport(kObjectType);
    rawReport.AddMember("timestampUs", (uint64_t)m_lastInputReportTimestamp, a);
    rawReport.AddMember("reportId", (int)m_lastInputReportId, a);
    rawReport.AddMember("byteLength", (int)m_lastInputReport.size(), a);
    rawReport.AddMember("hex", Value(BytesToHexString(m_lastInputReport.data(), m_lastInputReport.size()).c_str(), a), a);
    Value rawBytes(kArrayType);
    for (uint8_t b : m_lastInputReport) {
        rawBytes.PushBack((int)b, a);
    }
    rawReport.AddMember("bytes", rawBytes, a);
    d.AddMember("rawInputReport", rawReport, a);

    Value buttons(kObjectType);
    buttons.AddMember("pressedUsages", usageToJson(m_lastButtonUsages), a);
    buttons.AddMember("pressedConsumerUsages", usageToJson(m_lastConsumerControlPressed), a);
    buttons.AddMember("guidePressed", !m_lastConsumerControlPressed.empty() || m_lastConsumerControlPressedOverflow, a);
    d.AddMember("buttons", buttons, a);

    Value axes(kArrayType);
    for (const auto& dbg : m_debugAxes) {
        Value item(kObjectType);
        item.AddMember("usagePage", (int)dbg.usagePage, a);
        item.AddMember("usage", (int)dbg.usage, a);
        item.AddMember("raw", (uint64_t)dbg.rawValue, a);
        item.AddMember("signedRaw", (int)dbg.signedValue, a);
        item.AddMember("logicalMin", (int)dbg.logMin, a);
        item.AddMember("logicalMax", (int)dbg.logMax, a);
        item.AddMember("physicalMin", (int)dbg.physicalMin, a);
        item.AddMember("physicalMax", (int)dbg.physicalMax, a);
        item.AddMember("bitSize", (int)dbg.bitSize, a);
        item.AddMember("reportCount", (int)dbg.reportCount, a);
        item.AddMember("reportId", (int)dbg.reportId, a);
        item.AddMember("normalized", dbg.normalized, a);
        item.AddMember("role", Value(AxisRoleToString(static_cast<AxisRole>(dbg.role)), a), a);
        axes.PushBack(item, a);
    }
    d.AddMember("axes", axes, a);

    Value descriptors(kObjectType);
    Value hidCaps(kObjectType);
    hidCaps.AddMember("usagePage", (int)m_caps.UsagePage, a);
    hidCaps.AddMember("usage", (int)m_caps.Usage, a);
    hidCaps.AddMember("inputReportByteLength", (int)m_caps.InputReportByteLength, a);
    hidCaps.AddMember("outputReportByteLength", (int)m_caps.OutputReportByteLength, a);
    hidCaps.AddMember("featureReportByteLength", (int)m_caps.FeatureReportByteLength, a);
    hidCaps.AddMember("numberInputButtonCaps", (int)m_caps.NumberInputButtonCaps, a);
    hidCaps.AddMember("numberInputValueCaps", (int)m_caps.NumberInputValueCaps, a);
    hidCaps.AddMember("numberOutputButtonCaps", (int)m_caps.NumberOutputButtonCaps, a);
    hidCaps.AddMember("numberOutputValueCaps", (int)m_caps.NumberOutputValueCaps, a);
    hidCaps.AddMember("numberFeatureButtonCaps", (int)m_caps.NumberFeatureButtonCaps, a);
    hidCaps.AddMember("numberFeatureValueCaps", (int)m_caps.NumberFeatureValueCaps, a);
    hidCaps.AddMember("numberLinkCollectionNodes", (int)m_caps.NumberLinkCollectionNodes, a);
    descriptors.AddMember("hidCaps", hidCaps, a);
    descriptors.AddMember("inputValueCaps", serializeValueCaps(m_hidMonitorDescriptorCache.inputValueCaps), a);
    descriptors.AddMember("outputValueCaps", serializeValueCaps(m_hidMonitorDescriptorCache.outputValueCaps), a);
    descriptors.AddMember("featureValueCaps", serializeValueCaps(m_hidMonitorDescriptorCache.featureValueCaps), a);
    descriptors.AddMember("inputButtonCaps", serializeButtonCaps(m_hidMonitorDescriptorCache.inputButtonCaps), a);
    descriptors.AddMember("outputButtonCaps", serializeButtonCaps(m_hidMonitorDescriptorCache.outputButtonCaps), a);
    descriptors.AddMember("featureButtonCaps", serializeButtonCaps(m_hidMonitorDescriptorCache.featureButtonCaps), a);

    Value linkCollections(kArrayType);
    for (const auto& node : m_hidMonitorDescriptorCache.linkCollections) {
        Value item(kObjectType);
        item.AddMember("linkUsagePage", (int)node.LinkUsagePage, a);
        item.AddMember("linkUsage", (int)node.LinkUsage, a);
        item.AddMember("parent", (int)node.Parent, a);
        item.AddMember("firstChild", (int)node.FirstChild, a);
        item.AddMember("nextSibling", (int)node.NextSibling, a);
        item.AddMember("collectionType", (int)node.CollectionType, a);
        item.AddMember("isAlias", node.IsAlias != 0, a);
        linkCollections.PushBack(item, a);
    }
    descriptors.AddMember("linkCollections", linkCollections, a);

    Value reportDescriptor(kObjectType);
    reportDescriptor.AddMember("loaded", m_hidMonitorDescriptorCache.reportDescriptorLoaded, a);
    reportDescriptor.AddMember("available", !m_hidMonitorDescriptorCache.reportDescriptorBytes.empty(), a);
    reportDescriptor.AddMember("error", Value(m_hidMonitorDescriptorCache.reportDescriptorError.c_str(), a), a);
    addBytes(reportDescriptor, "payload", m_hidMonitorDescriptorCache.reportDescriptorBytes);
    descriptors.AddMember("reportDescriptor", reportDescriptor, a);

    Value physicalDescriptor(kObjectType);
    physicalDescriptor.AddMember("loaded", m_hidMonitorDescriptorCache.physicalDescriptorLoaded, a);
    physicalDescriptor.AddMember("available", !m_hidMonitorDescriptorCache.physicalDescriptorBytes.empty(), a);
    physicalDescriptor.AddMember("error", Value(m_hidMonitorDescriptorCache.physicalDescriptorError.c_str(), a), a);
    addBytes(physicalDescriptor, "payload", m_hidMonitorDescriptorCache.physicalDescriptorBytes);
    descriptors.AddMember("physicalDescriptor", physicalDescriptor, a);

    Value preparsed(kObjectType);
    preparsed.AddMember("byteLength", (int)m_preparsedBuffer.size(), a);
    preparsed.AddMember("hex", Value(BytesToHexString(m_preparsedBuffer.data(), m_preparsedBuffer.size()).c_str(), a), a);
    descriptors.AddMember("preparsedData", preparsed, a);

    d.AddMember("descriptors", descriptors, a);

    Value protocolNotes(kObjectType);
    protocolNotes.AddMember("hasProtocolHandler", m_protocolHandler != nullptr, a);
    protocolNotes.AddMember("protocolName", Value(m_protocolHandler ? m_protocolHandler->GetProtocolName().c_str() : "Generic HID", a), a);
    protocolNotes.AddMember("layoutType", Value(m_layoutType.c_str(), a), a);
    protocolNotes.AddMember("matchByAxisIndex", m_profile ? m_profile->matchByAxisIndex : false, a);
    d.AddMember("protocolNotes", protocolNotes, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

std::string GamepadHID::BuildHidFeatureProbeJSON() const {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    Value reports(kArrayType);
    Value errors(kArrayType);

    HANDLE h = CreateFileW(
        m_devicePath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);

    if (h == INVALID_HANDLE_VALUE) {
        errors.PushBack(Value("Failed to open HID device for feature probing.", a), a);
    } else if (m_caps.FeatureReportByteLength == 0) {
        errors.PushBack(Value("Device does not advertise feature reports.", a), a);
        CloseHandle(h);
        h = INVALID_HANDLE_VALUE;
    }

    if (h != INVALID_HANDLE_VALUE) {
        std::set<uint8_t> reportIds;
        for (const auto& cap : m_hidMonitorDescriptorCache.featureValueCaps) {
            reportIds.insert(cap.ReportID);
        }
        for (const auto& cap : m_hidMonitorDescriptorCache.featureButtonCaps) {
            reportIds.insert(cap.ReportID);
        }
        if (reportIds.empty()) {
            reportIds.insert(0);
        }

        for (uint8_t reportId : reportIds) {
            std::vector<uint8_t> buf(m_caps.FeatureReportByteLength, 0);
            buf[0] = reportId;

            Value item(kObjectType);
            item.AddMember("reportId", (int)reportId, a);
            item.AddMember("byteLength", (int)buf.size(), a);
            if (HidD_GetFeature(h, buf.data(), (ULONG)buf.size())) {
                item.AddMember("success", true, a);
                item.AddMember("hex", Value(BytesToHexString(buf.data(), buf.size()).c_str(), a), a);
                Value bytes(kArrayType);
                for (uint8_t b : buf) {
                    bytes.PushBack((int)b, a);
                }
                item.AddMember("bytes", bytes, a);
            } else {
                item.AddMember("success", false, a);
                item.AddMember("hex", "", a);
                item.AddMember("error", Value("HidD_GetFeature failed.", a), a);
            }
            reports.PushBack(item, a);
        }

        CloseHandle(h);
    }

    d.AddMember("featureReports", reports, a);
    d.AddMember("errors", errors, a);
    d.AddMember("timestampUs", (uint64_t)GetTimestampUs(), a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

std::string GamepadHID::GetHidMonitorSnapshotJSON() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return BuildHidMonitorSnapshotJSONLocked();
}

std::string GamepadHID::ProbeHidFeatureReportsJSON() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return BuildHidFeatureProbeJSON();
}

// ─── 重新查询设备数据库中的自定义名称或布局 ───
// 当用户在前端修改了自定义映射或设备信息时调用，使更改能立即在 UI 上生效。
void GamepadHID::RefreshDbLookup() {
    auto dbEntry = DeviceDatabase::Instance().Lookup(
        static_cast<uint16_t>(m_vendorId),
        static_cast<uint16_t>(m_productId));
    if (dbEntry.has_value()) {
        m_dbNameOverride = dbEntry->name;
        if (!dbEntry->layout.empty()) {
            m_layoutType = dbEntry->layout;
        }
    } else {
        // 如果数据库中没有该条目，则清除覆盖值，并根据设备类型重新推断布局。
        m_dbNameOverride.clear();
        if (m_isXInputIG)        m_layoutType = "xbox";
        else                     m_layoutType = "generic";
    }
}
