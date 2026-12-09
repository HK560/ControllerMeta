#include "GamepadManager.h"
#include "GamepadXInput.h"
#include "GameInputHelper.h"
#include "ISteamService.h"
#include "SettingsManager.h"
#include "AppHost.h"
#include <cfgmgr32.h>
#include <devpkey.h>
#include <iostream>
#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <unordered_set>
#include "Logger.h"

#pragma comment(lib, "cfgmgr32.lib")

namespace {

constexpr size_t kMaxPendingHidInitializationReports = 16;
// 后台监控线程周期为 100ms，每 20 次 tick（约 2 秒）做一次 HID Raw Input 句柄存活性对账。
constexpr uint32_t kHidReconcileIntervalTicks = 20;

// Windows HID 设备接口路径不区分大小写，比较前统一转为小写 ASCII。
std::string NormalizeDevicePathForCompare(const std::string& path) {
    std::string normalized;
    normalized.reserve(path.size());
    for (unsigned char ch : path) {
        normalized.push_back(static_cast<char>(std::tolower(ch)));
    }
    return normalized;
}

// Steam Input 等覆盖层会 hook GetRawInputDeviceList 隐藏原生 HID 手柄，
// 但该句柄在内核中仍有效（WM_INPUT 与 GetRawInputDeviceInfoW 仍可正常工作）。
// 对缺失于枚举列表的已连接句柄做二次存活性校验（Raw Input 句柄 + 路径/VID/PID + PnP 在位状态），
// 避免每 2 秒周期对账误删在线手柄导致界面定时闪烁与 HID 间歇性消失。
bool IsRawInputHidHandleStillAlive(
    HANDLE hDevice,
    const std::string& expectedNormalizedPath,
    uint16_t expectedVid,
    uint16_t expectedPid) {
    if (!hDevice) {
        return false;
    }

    RID_DEVICE_INFO deviceInfo = {};
    UINT infoSize = sizeof(RID_DEVICE_INFO);
    deviceInfo.cbSize = sizeof(RID_DEVICE_INFO);
    if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICEINFO, &deviceInfo, &infoSize) == (UINT)-1) {
        return false;
    }
    if (deviceInfo.dwType != RIM_TYPEHID ||
        static_cast<uint16_t>(deviceInfo.hid.dwVendorId) != expectedVid ||
        static_cast<uint16_t>(deviceInfo.hid.dwProductId) != expectedPid) {
        return false;
    }

    UINT nameSize = 0;
    if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, nullptr, &nameSize) == (UINT)-1 || nameSize == 0) {
        return false;
    }
    std::wstring currentPath(nameSize, L'\0');
    if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, currentPath.data(), &nameSize) == (UINT)-1) {
        return false;
    }
    while (!currentPath.empty() && currentPath.back() == L'\0') {
        currentPath.pop_back();
    }

    if (!expectedNormalizedPath.empty()) {
        const int utf8Size = WideCharToMultiByte(
            CP_UTF8, 0, currentPath.c_str(), static_cast<int>(currentPath.length()),
            nullptr, 0, nullptr, nullptr);
        if (utf8Size <= 0) {
            return false;
        }
        std::string currentPathUtf8(static_cast<size_t>(utf8Size), '\0');
        WideCharToMultiByte(
            CP_UTF8, 0, currentPath.c_str(), static_cast<int>(currentPath.length()),
            &currentPathUtf8[0], utf8Size, nullptr, nullptr);
        if (NormalizeDevicePathForCompare(currentPathUtf8) != expectedNormalizedPath) {
            return false;
        }
    }

    // 进一步通过 PnP 设备节点确认物理设备仍在位（未拔出/未进入幽灵态）。
    // cfgmgr32 不受 Steam Input Raw Input hook 影响，CM_LOCATE_DEVNODE_NORMAL 仅在设备当前在位时返回成功。
    WCHAR instanceId[512] = {};
    DEVPROPTYPE propType = 0;
    ULONG propSize = sizeof(instanceId);
    const CONFIGRET interfaceCr = CM_Get_Device_Interface_PropertyW(
        currentPath.c_str(),
        &DEVPKEY_Device_InstanceId,
        &propType,
        reinterpret_cast<PBYTE>(instanceId),
        &propSize,
        0);
    if (interfaceCr == CR_NO_SUCH_DEVICE_INTERFACE) {
        return false;
    }
    if (interfaceCr == CR_SUCCESS && instanceId[0] != L'\0') {
        DEVINST devInst = 0;
        if (CM_Locate_DevNodeW(&devInst, instanceId, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) {
            return false;
        }
    }

    return true;
}

bool IsNullGuid(const GUID& guid) {
    return IsEqualGUID(guid, GUID_NULL);
}

bool TextContains(const std::string& text, const char* needle) {
    return text.find(needle) != std::string::npos;
}

DeviceTreeInfo BuildSteamInputTreeInfo(uint64_t handle, int typeId, const std::string& typeName) {
    DeviceTreeInfo info;
    info.devicePath = "SteamInput\\" + std::to_string(handle);
    info.instanceId = "SteamInput\\Type_" + std::to_string(typeId);
    info.friendlyName = typeName.empty() ? "Steam Input Controller" : typeName;
    info.description = info.friendlyName;
    return info;
}

DeviceTreeInfo BuildXInputTreeInfo(int slotIndex) {
    DeviceTreeInfo info;
    info.devicePath = "XInput\\User" + std::to_string(slotIndex);
    info.instanceId = info.devicePath;
    info.friendlyName = "Xbox Controller (XInput " + std::to_string(slotIndex) + ")";
    info.description = info.friendlyName;
    return info;
}

bool HasEnabledRuleId(const std::vector<DeviceFilterRule>& rules, const std::string& ruleId) {
    if (ruleId.empty()) return false;
    for (const auto& rule : rules) {
        if (rule.enabled && rule.id == ruleId) return true;
    }
    return false;
}

bool SteamTypeLikelyMatchesDevice(const SteamControllerInfo& info, const IGamepad& device) {
    const uint16_t vid = device.GetVendorId();
    const std::string& type = info.typeName;
    switch (vid) {
        case 0x054C:
            return TextContains(type, "PlayStation");
        case 0x045E:
            return TextContains(type, "Xbox");
        case 0x057E:
            return TextContains(type, "Switch");
        case 0x28DE:
            return TextContains(type, "Steam");
        default:
            return TextContains(type, "Generic");
    }
}

} // namespace


GamepadManager::~GamepadManager() {
    StopMonitor();

    std::unordered_map<void*, std::shared_ptr<GamepadHID>> hidDevices;
    std::array<std::shared_ptr<IGamepad>, 4> xinputSlots;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        hidDevices = std::move(m_hidDevices);
        for (size_t i = 0; i < xinputSlots.size(); ++i) {
            xinputSlots[i] = std::move(m_xinputSlots[i]);
        }
    }

    hidDevices.clear();
    for (auto& slot : xinputSlots) {
        slot.reset();
    }
}

bool GamepadManager::Register(HWND hwnd) {
    m_hwnd = hwnd;

    // 注册多种 HID 类型以确保广泛兼容性（0x01/0x04 Joystick、0x01/0x05 Game Pad、0x01/0x08 Multi-axis Controller）
    RAWINPUTDEVICE rid[3] = {};
    
    rid[0].usUsagePage = 0x01;
    rid[0].usUsage = 0x05; // Game Pad
    rid[0].dwFlags = RIDEV_INPUTSINK | RIDEV_DEVNOTIFY;
    rid[0].hwndTarget = hwnd;

    rid[1].usUsagePage = 0x01;
    rid[1].usUsage = 0x04; // Joystick
    rid[1].dwFlags = RIDEV_INPUTSINK | RIDEV_DEVNOTIFY;
    rid[1].hwndTarget = hwnd;

    rid[2].usUsagePage = 0x01;
    rid[2].usUsage = 0x08; // Multi-axis Controller
    rid[2].dwFlags = RIDEV_INPUTSINK | RIDEV_DEVNOTIFY;
    rid[2].hwndTarget = hwnd;

    if (!RegisterRawInputDevices(rid, 3, sizeof(RAWINPUTDEVICE))) {
        LogToFrontend("[GamepadManager] Failed to register Raw Input devices.", "error");
        return false;
    }

    LogToFrontend("[GamepadManager] Raw Input registered for Gamepad, Joystick, and Multi-axis Controller.");

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        m_initialHidScanPending = true;
    }

    return true;
}

bool GamepadManager::ProcessInput(LPARAM lParam) {
    // 使用 GetRawInputData 读取本条 WM_INPUT 消息绑定的 RAWINPUT 数据。
    // 注意：此处不使用 GetRawInputBuffer。虽然它能批量处理多条报告，但它读取的是独立
    // 的累积队列。在 WM_INPUT handler 内调用时，当前消息数据尚未提交到该队列，
    // 导致返回 0 条并静默丢弃所有报告。GetRawInputData 才是此处的正确 API。
    
    // 1. 探测数据大小：首次调用 GetRawInputData 并将 pData 设为 nullptr，以获取本次 RAWINPUT 数据的字节数。
    // 参数说明：
    // - (HRAWINPUT)lParam: WM_INPUT 消息提供的原始输入句柄。
    // - RID_INPUT: 指定获取原始输入数据（对应的还有 RID_HEADER 获取头部）。
    // - nullptr: 传空表示仅查询大小。
    // - &dataSize: 返回所需的缓冲区字节数。
    // - sizeof(RAWINPUTHEADER): 结构体头部大小，用于 API 版本校验。
    UINT dataSize = 0;
    GetRawInputData((HRAWINPUT)lParam, RID_INPUT, nullptr, &dataSize, sizeof(RAWINPUTHEADER));

    if (dataSize == 0) return false;

    // 2. 读取实际数据：根据获取的大小调整缓冲区并填充数据。
    m_inputBuffer.resize(dataSize);
    if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, m_inputBuffer.data(), &dataSize, sizeof(RAWINPUTHEADER)) != dataSize) {
        return false;
    }

    // 提取解析后的 RAWINPUT 指针及检验数据类型
    RAWINPUT* raw = reinterpret_cast<RAWINPUT*>(m_inputBuffer.data());
    if (raw->header.dwType != RIM_TYPEHID) return false;

    // 获取设备句柄
    HANDLE hDevice = raw->header.hDevice;

    // 每个 RAWINPUT 消息可能包含多条 HID 报告（dwCount > 1）
    BYTE* reportData = raw->data.hid.bRawData;
    DWORD reportSize = raw->data.hid.dwSizeHid;
    DWORD reportCount = raw->data.hid.dwCount;

    // 若尚未在 m_hidDevices 中注册，检查拦截/过滤状态并暂存初始化 SPI 应答
    std::shared_ptr<GamepadHID> device;
    bool activeInputDevice = false;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        auto it = m_hidDevices.find(hDevice);
        if (it != m_hidDevices.end()) {
            device = it->second;
            activeInputDevice = (GetActiveDeviceLocked().get() == device.get());
        } else {
            auto blockedIt = m_blockedHidDeviceGenerations.find(hDevice);
            if (blockedIt != m_blockedHidDeviceGenerations.end() &&
                blockedIt->second == m_hidDiscoveryGenerations[hDevice]) {
                return false;
            }
            auto ignoredIt = m_ignoredHidDeviceGenerations.find(hDevice);
            if (ignoredIt != m_ignoredHidDeviceGenerations.end() &&
                ignoredIt->second == m_hidDiscoveryGenerations[hDevice]) {
                return false;
            }
            if (reportSize > 0) {
            // 后台设备发现期间可能收到 Switch SPI 应答，仅保留有限校准应答；常规 0x30 状态报告可等发布后再处理
            for (DWORD i = 0; i < reportCount; ++i) {
                const BYTE* report = reportData + i * reportSize;
                if (report[0] == 0x21) {
                    const uint64_t generation = m_hidDiscoveryGenerations[hDevice];
                    auto& pending = m_pendingHidInitializationReports[hDevice];
                    if (pending.generation != generation) {
                        pending.generation = generation;
                        pending.reports.clear();
                    }
                    if (pending.reports.size() < kMaxPendingHidInitializationReports) {
                        pending.reports.emplace_back(report, report + reportSize);
                    }
                }
            }
        }
        }
    }

    if (!device) {
        QueueDeviceDiscovery(hDevice);
        return false;
    }

    // Direct HID 模式下，优先由后台 poll 线程解析报告以获得更精确的时间戳。
    // 但部分设备（典型：Xbox One 蓝牙）的驱动仅向前台焦点窗口路由 HID 报告，
    // 导致 ReadFile 在 WebView2 获得焦点后永久阻塞。
    // 当 Direct HID 线程在最近 500ms 内未收到任何报告时，回退到 WM_INPUT 路径，
    // 确保这类设备始终有数据。WM_INPUT 的 RIDEV_INPUTSINK 注册不受焦点影响。
    if (device->IsDirectPollActive() && device->HasRecentDirectPollData(500)) {
        return activeInputDevice; // Direct HID owns parsing; WM_INPUT still clocks active-device realtime flush.
    }

    // 通知用户已回退到 WM_INPUT 模式（每个设备仅通知一次）
    static std::set<std::string> notifiedDevices;
    if (device->IsDirectPollActive()) {
        std::string deviceKey = device->GetName();
        if (notifiedDevices.find(deviceKey) == notifiedDevices.end()) {
            AppHost::Get().ShowToast("toast.bluetooth_fallback", "info", 4000);
            notifiedDevices.insert(deviceKey);
        }
    }

    // 批量投递时间戳修正：
    // Windows 可能一次投递多个报告（尤其是高频设备如 8000Hz）。
    // 如果直接在循环中调用 ParseHidReport，所有报告会被打上几乎相同的时间戳，
    // 导致计算出的回报率虚高（如 19000Hz）。
    //
    // 优化策略：仅处理最新的报告，丢弃旧报告。
    // 理由：
    // 1. 批量投递说明系统繁忙，旧报告的时间戳已不准确
    // 2. 估算时间戳依赖 cachedRate，但 cachedRate 本身从历史时间戳计算而来（循环依赖）
    // 3. 在设备刚连接或回报率突变时，估算会严重偏离实际值
    // 4. 8000Hz 设备下，丢弃几个报告不影响测量精度（每秒仍有数千样本）
    if (reportCount > 1) {
        // 仅处理最新报告，避免时间戳污染
        device->ParseHidReport(reportData + (reportCount - 1) * reportSize, reportSize);
    } else {
        // 单个报告：直接解析，让 ParseHidReport 内部获取时间戳
        device->ParseHidReport(reportData, reportSize);
    }

    return activeInputDevice;
}

void GamepadManager::ProcessArrival(HANDLE hDevice) {
    char logBuf[160];
    snprintf(logBuf, sizeof(logBuf), "[HID][Scan] Device arrival received: handle=%p", hDevice);
    LogToFrontend(logBuf, "debug");
    QueueDeviceDiscovery(hDevice);
}

void GamepadManager::QueueInitialHidScan() {
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        if (!m_initialHidScanPending) return;
        m_initialHidScanPending = false;
    }

    LogToFrontend("[HID][Scan] Starting initial Raw Input device scan.", "debug");

    UINT numDevices = 0;
    if (GetRawInputDeviceList(nullptr, &numDevices, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1) {
        char logBuf[192];
        snprintf(logBuf, sizeof(logBuf), "[HID][Scan] Failed to query Raw Input device count: error=%lu", GetLastError());
        LogToFrontend(logBuf, "error");
        return;
    }
    if (numDevices == 0) {
        LogToFrontend("[HID][Scan] Initial scan completed: raw=0, hidCandidates=0.", "debug");
        return;
    }

    std::vector<RAWINPUTDEVICELIST> deviceList(numDevices);
    if (GetRawInputDeviceList(deviceList.data(), &numDevices, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1) {
        char logBuf[192];
        snprintf(logBuf, sizeof(logBuf), "[HID][Scan] Failed to enumerate Raw Input devices: error=%lu", GetLastError());
        LogToFrontend(logBuf, "error");
        return;
    }

    size_t hidCandidates = 0;
    for (const auto& dev : deviceList) {
        if (dev.dwType == RIM_TYPEHID) {
            ++hidCandidates;
            QueueDeviceDiscovery(dev.hDevice);
        }
    }

    char logBuf[192];
    snprintf(logBuf, sizeof(logBuf), "[HID][Scan] Initial scan completed: raw=%u, hidCandidates=%zu.", numDevices, hidCandidates);
    LogToFrontend(logBuf, "debug");
}

void GamepadManager::QueueDeviceDiscovery(HANDLE hDevice) {
    if (!hDevice) return;

    std::lock_guard<std::mutex> lock(m_deviceMutex);
    if (m_hidDevices.find(hDevice) != m_hidDevices.end()) return;

    const uint64_t generation = m_hidDiscoveryGenerations[hDevice];
    auto blocked = m_blockedHidDeviceGenerations.find(hDevice);
    if (blocked != m_blockedHidDeviceGenerations.end() && blocked->second == generation) {
        return;
    }
    auto ignored = m_ignoredHidDeviceGenerations.find(hDevice);
    if (ignored != m_ignoredHidDeviceGenerations.end() && ignored->second == generation) {
        return;
    }
    auto pending = m_pendingHidDiscoveryGenerations.find(hDevice);
    if (pending != m_pendingHidDiscoveryGenerations.end() && pending->second == generation) {
        return;
    }

    m_pendingHidDiscoveryGenerations[hDevice] = generation;
    m_pendingHidDiscoveryQueue.push_back({hDevice, generation});
}

void GamepadManager::ProcessPendingDeviceDiscovery() {
    bool anyAdded = false;

    // 限制单次 tick 最多消费当前快照长度，避免极端情况下无限循环阻塞监控线程。
    size_t maxBatch = 0;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        maxBatch = m_pendingHidDiscoveryQueue.size();
    }

    for (size_t processed = 0; processed < maxBatch; ++processed) {
        HidDiscoveryRequest request;
        {
            std::lock_guard<std::mutex> lock(m_deviceMutex);
            if (m_pendingHidDiscoveryQueue.empty()) break;

            request = m_pendingHidDiscoveryQueue.front();
            m_pendingHidDiscoveryQueue.pop_front();

            auto pending = m_pendingHidDiscoveryGenerations.find(request.handle);
            if (pending == m_pendingHidDiscoveryGenerations.end() ||
                pending->second != request.generation ||
                m_hidDiscoveryGenerations[request.handle] != request.generation) {
                if (pending != m_pendingHidDiscoveryGenerations.end() && pending->second == request.generation) {
                    m_pendingHidDiscoveryGenerations.erase(pending);
                }
                continue;
            }
        }

        const bool added = DiscoverDevice(request.handle, request.generation);
        {
            std::lock_guard<std::mutex> lock(m_deviceMutex);
            auto pending = m_pendingHidDiscoveryGenerations.find(request.handle);
            if (pending != m_pendingHidDiscoveryGenerations.end() && pending->second == request.generation) {
                m_pendingHidDiscoveryGenerations.erase(pending);
            }
            if (!added) {
                auto reports = m_pendingHidInitializationReports.find(request.handle);
                if (reports != m_pendingHidInitializationReports.end() &&
                    reports->second.generation == request.generation) {
                    m_pendingHidInitializationReports.erase(reports);
                }
            }
        }

        if (added) {
            anyAdded = true;
        }
    }

    if (anyAdded || m_filterStateChanged.exchange(false, std::memory_order_acq_rel)) {
        m_forceListPushPending.store(true, std::memory_order_release);
    }
}

bool GamepadManager::DiscoverDevice(HANDLE hDevice, uint64_t expectedGeneration) {
    bool logFailures = false;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        if (m_hidDevices.find(hDevice) != m_hidDevices.end() ||
            m_hidDiscoveryGenerations[hDevice] != expectedGeneration) return false;
        auto [it, inserted] = m_loggedHidDiscoveryFailureGenerations.emplace(hDevice, expectedGeneration);
        if (!inserted && it->second != expectedGeneration) {
            it->second = expectedGeneration;
            logFailures = true;
        } else {
            logFailures = inserted;
        }
    }

    RID_DEVICE_INFO deviceInfo = {};
    UINT infoSize = sizeof(RID_DEVICE_INFO);
    deviceInfo.cbSize = sizeof(RID_DEVICE_INFO);
    
    if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICEINFO, &deviceInfo, &infoSize) == (UINT)-1) {
        char logBuf[224];
        snprintf(logBuf, sizeof(logBuf), "[HID][Scan] RIDI_DEVICEINFO failed: handle=%p, generation=%llu, error=%lu",
                 hDevice, expectedGeneration, GetLastError());
        if (logFailures) LogToFrontend(logBuf, "warn");
        return false;
    }

    // 仅保留 Usage Page 0x01（Generic Desktop）下的游戏控制器（Joystick 0x04 / Game Pad 0x05 / Multi-axis 0x08）
    if (deviceInfo.dwType != RIM_TYPEHID ||
        deviceInfo.hid.usUsagePage != 0x01 ||
        (deviceInfo.hid.usUsage != 0x04 && deviceInfo.hid.usUsage != 0x05 && deviceInfo.hid.usUsage != 0x08)) {
        // 缓存已确认非手柄的 HID 句柄，避免周期性对账反复触发系统信息查询。
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        if (m_hidDiscoveryGenerations[hDevice] == expectedGeneration) {
            m_ignoredHidDeviceGenerations[hDevice] = expectedGeneration;
            m_loggedHidDiscoveryFailureGenerations.erase(hDevice);
        }
        return false;
    }

    // 获取用于 HID 解析的预解析数据
    UINT ppSize = 0;
    if (GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, nullptr, &ppSize) == (UINT)-1) {
        char logBuf[224];
        snprintf(logBuf, sizeof(logBuf), "[HID][Recognition] Preparsed-data size query failed: handle=%p, error=%lu",
                 hDevice, GetLastError());
        if (logFailures) LogToFrontend(logBuf, "warn");
        return false;
    }
    if (ppSize == 0) {
        char logBuf[160];
        snprintf(logBuf, sizeof(logBuf), "[HID][Recognition] Preparsed data is empty: handle=%p", hDevice);
        if (logFailures) LogToFrontend(logBuf, "warn");
        return false;
    }

    std::vector<uint8_t> ppBuffer(ppSize);
    if (GetRawInputDeviceInfoW(hDevice, RIDI_PREPARSEDDATA, ppBuffer.data(), &ppSize) == (UINT)-1) {
        char logBuf[224];
        snprintf(logBuf, sizeof(logBuf), "[HID][Recognition] Failed to read preparsed data: handle=%p, bytes=%u, error=%lu",
                 hDevice, ppSize, GetLastError());
        if (logFailures) LogToFrontend(logBuf, "warn");
        return false;
    }

    PHIDP_PREPARSED_DATA preparsedData = reinterpret_cast<PHIDP_PREPARSED_DATA>(ppBuffer.data());

    UINT nameSize = 0;
    if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, nullptr, &nameSize) == (UINT)-1) {
        char logBuf[224];
        snprintf(logBuf, sizeof(logBuf), "[HID][Recognition] Device path query failed: handle=%p, error=%lu",
                 hDevice, GetLastError());
        if (logFailures) LogToFrontend(logBuf, "warn");
        return false;
    }
    if (nameSize == 0) {
        char logBuf[160];
        snprintf(logBuf, sizeof(logBuf), "[HID][Recognition] Device path is empty: handle=%p", hDevice);
        if (logFailures) LogToFrontend(logBuf, "warn");
        return false;
    }
    std::wstring devicePath(nameSize, L'\0');
    if (GetRawInputDeviceInfoW(hDevice, RIDI_DEVICENAME, devicePath.data(), &nameSize) == (UINT)-1) {
        char logBuf[224];
        snprintf(logBuf, sizeof(logBuf), "[HID][Recognition] Failed to read device path: handle=%p, error=%lu",
                 hDevice, GetLastError());
        if (logFailures) LogToFrontend(logBuf, "warn");
        return false;
    }

    if (!devicePath.empty() && devicePath.back() == L'\0') {
        devicePath.pop_back();
    }

    // 查询设备树信息并执行用户配置的屏蔽规则检查（在创建 GamepadHID 和启动轮询之前拦截）
    DeviceTreeInfo treeInfo = DeviceFilter::QueryDeviceTreeInfoByInterfacePath(
        devicePath,
        static_cast<uint16_t>(deviceInfo.hid.dwVendorId),
        static_cast<uint16_t>(deviceInfo.hid.dwProductId),
        deviceInfo.hid.usUsagePage,
        deviceInfo.hid.usUsage);
    const auto filterRules = SettingsManager::Get().GetDeviceFilterRules();
    const DeviceFilterRule* matchedRule = DeviceFilter::FindMatchingRule(treeInfo, filterRules);
    if (matchedRule != nullptr) {
        const std::string matchedRuleId = matchedRule->id;
        const bool propagateToContainer = DeviceFilter::ShouldPropagateRuleToContainer(*matchedRule);
        std::string blockedName = !treeInfo.friendlyName.empty()
            ? treeInfo.friendlyName
            : (!treeInfo.description.empty() ? treeInfo.description : "HID Device");
        {
            std::lock_guard<std::mutex> lock(m_deviceMutex);
            if (m_hidDiscoveryGenerations[hDevice] != expectedGeneration) {
                return false;
            }
            m_blockedHidDeviceGenerations[hDevice] = expectedGeneration;
            BlockedDeviceRecord record;
            record.protocol = "HID";
            record.displayName = blockedName;
            record.matchedRuleId = matchedRuleId;
            record.blockReason = "direct";
            record.propagateToContainer = propagateToContainer;
            record.treeInfo = std::move(treeInfo);
            m_blockedHidDevices[hDevice] = std::move(record);
            m_loggedHidDiscoveryFailureGenerations.erase(hDevice);
            m_filterStateChanged.store(true, std::memory_order_release);
        }
        char blockLog[384];
        snprintf(blockLog, sizeof(blockLog),
                 "[HID][Filter] Blocked device: name=\"%s\", VID=%04X, PID=%04X, rule=%s",
                 blockedName.c_str(),
                 static_cast<UINT>(deviceInfo.hid.dwVendorId),
                 static_cast<UINT>(deviceInfo.hid.dwProductId),
                 matchedRuleId.c_str());
        LogToFrontend(blockLog, "info");
        return false;
    }

    char diagBuf[512];
    snprintf(diagBuf, sizeof(diagBuf), "[HID][Recognition] Initializing: handle=%p generation=%llu VID=0x%04X PID=0x%04X Page=0x%04X Usage=0x%04X preparsedBytes=%u",
             hDevice, expectedGeneration,
             (UINT)deviceInfo.hid.dwVendorId, (UINT)deviceInfo.hid.dwProductId, 
             (UINT)deviceInfo.hid.usUsagePage, (UINT)deviceInfo.hid.usUsage, ppSize);
    LogToFrontend(diagBuf);

    auto device = std::make_shared<GamepadHID>();
    device->Initialize(hDevice, preparsedData, ppBuffer, devicePath,
                       deviceInfo.hid.usUsagePage, deviceInfo.hid.usUsage,
                       deviceInfo.hid.dwVendorId, deviceInfo.hid.dwProductId);

    int size_needed = WideCharToMultiByte(CP_UTF8, 0, devicePath.c_str(), (int)devicePath.length(), NULL, 0, NULL, NULL);
    std::string pathNarrow(size_needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, devicePath.c_str(), (int)devicePath.length(), &pathNarrow[0], size_needed, NULL, NULL);

    bool startDirectPoll = false;
    bool statsOnlyMode = false;
    bool statsOnlyRawLatency = true;
    bool onlyOnStickChange = false;
    const std::string deviceName = device->GetName();
    HWND notifyHwnd = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        if (m_hidDevices.find(hDevice) != m_hidDevices.end() ||
            m_hidDiscoveryGenerations[hDevice] != expectedGeneration) {
            return false;
        }
        startDirectPoll = m_directHIDMode;
        statsOnlyMode = m_statsOnlyMode;
        statsOnlyRawLatency = m_statsOnlyRawLatency;
        onlyOnStickChange = m_onlyOnStickChange;
        notifyHwnd = m_notifyHwnd;
    }

    if (notifyHwnd) {
        device->SetNotifyWindow(notifyHwnd);
    }
    if (startDirectPoll) {
        device->SetStatsOnlyMode(statsOnlyMode);
        device->SetStatsOnlyRawLatency(statsOnlyRawLatency);
        device->SetLatencyOnlyOnStickChange(onlyOnStickChange);
        device->StartDirectPoll();
    }

    // 断联重连时，Windows Raw Input 可能尚未送达旧句柄的 GIDC_REMOVAL 就为同一设备路径分配了新句柄。
    // 发布新设备时按归一化 DevicePath 淘汰旧句柄条目，并在锁外停止和释放旧实例，彻底杜绝重复设备。
    const std::string normalizedNewPath = NormalizeDevicePathForCompare(device->GetDevicePath());
    std::vector<std::shared_ptr<GamepadHID>> replacedDevices;
    std::vector<std::pair<void*, std::string>> replacedLogs;
    bool aborted = false;

    // 发布前重放有限初始化应答；若重放期间仍有新 0x21 到达，循环排空后再原子发布设备，
    // 防止裸指针逃逸出锁外或遗漏初始化应答。
    for (;;) {
        std::deque<std::vector<uint8_t>> pendingReports;
        {
            std::lock_guard<std::mutex> lock(m_deviceMutex);
            if (m_hidDevices.find(hDevice) != m_hidDevices.end() ||
                m_hidDiscoveryGenerations[hDevice] != expectedGeneration) {
                m_pendingHidInitializationReports.erase(hDevice);
                aborted = true;
                break;
            }

            auto pending = m_pendingHidInitializationReports.find(hDevice);
            if (pending != m_pendingHidInitializationReports.end() &&
                pending->second.generation == expectedGeneration &&
                !pending->second.reports.empty()) {
                pendingReports = std::move(pending->second.reports);
                m_pendingHidInitializationReports.erase(pending);
            } else {
                if (pending != m_pendingHidInitializationReports.end()) {
                    m_pendingHidInitializationReports.erase(pending);
                }

                // 清理具有相同 DevicePath 的旧僵尸句柄条目
                if (!normalizedNewPath.empty()) {
                    for (auto it = m_hidDevices.begin(); it != m_hidDevices.end();) {
                        if (it->first != hDevice &&
                            NormalizeDevicePathForCompare(it->second->GetDevicePath()) == normalizedNewPath) {
                            const int oldXidx = it->second->GetXInputIndex();
                            if (oldXidx >= 0 && oldXidx < 4) {
                                m_pairedSlots[oldXidx] = false;
                            }
                            ++m_hidDiscoveryGenerations[it->first];
                            m_loggedHidDiscoveryFailureGenerations.erase(it->first);
                            m_pendingHidInitializationReports.erase(it->first);
                            m_activeHidTreeInfos.erase(it->first);
                            replacedLogs.emplace_back(it->first, it->second->GetName());
                            replacedDevices.push_back(std::move(it->second));
                            it = m_hidDevices.erase(it);
                            m_needsRepair = true;
                        } else {
                            ++it;
                        }
                    }
                }

                GamepadHID* rawPtr = device.get();
                bool shouldRepair = rawPtr->IsXInputIG();
                if (!shouldRepair) {
                    const GUID hidContainer = rawPtr->GetContainerId();
                    if (!IsNullGuid(hidContainer)) {
                        for (const auto& slot : m_xinputSlots) {
                            if (!slot || !slot->IsConnected()) continue;

                            const GUID slotContainer = slot->GetContainerId();
                            if (!IsNullGuid(slotContainer) && IsEqualGUID(slotContainer, hidContainer)) {
                                shouldRepair = true;
                                break;
                            }
                        }
                    }
                }
                if (shouldRepair) m_needsRepair = true;
                m_hidDevices[hDevice] = std::move(device);
                m_activeHidTreeInfos[hDevice] = std::move(treeInfo);
                m_loggedHidDiscoveryFailureGenerations.erase(hDevice);
                break;
            }
        }

        for (const auto& report : pendingReports) {
            device->ParseHidReport(report.data(), static_cast<DWORD>(report.size()));
        }
    }

    if (aborted) {
        device->StopDirectPoll();
        return false;
    }

    // 锁外停止并释放被同路径新句柄替换的旧设备，避免持锁等待后台轮询线程退出。
    for (size_t i = 0; i < replacedDevices.size(); ++i) {
        char replaceLog[384];
        snprintf(replaceLog, sizeof(replaceLog),
                 "[HID][Binding] Replaced stale handle=%p with new handle=%p for same device path: name=\"%s\"",
                 replacedLogs[i].first, hDevice, replacedLogs[i].second.c_str());
        LogToFrontend(replaceLog, "warn");
        replacedDevices[i]->StopDirectPoll();
        replacedDevices[i].reset();
    }

    char logBuf[512];
    snprintf(logBuf, sizeof(logBuf), "[HID][Binding] Published logical device: name=\"%s\", VID=%04X, PID=%04X, directPoll=%s, path=%s",
             deviceName.c_str(), deviceInfo.hid.dwVendorId, deviceInfo.hid.dwProductId,
             startDirectPoll ? "enabled" : "disabled", pathNarrow.c_str());
    LogToFrontend(logBuf);

    SteamService().UnlockAchievement("ACH_CTR_CONNECTED");

    return true;
}

void GamepadManager::SetSelectedDeviceId(const std::string& id) {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    m_selectedDeviceId = id;
}

std::string GamepadManager::GetSelectedDeviceId() const {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    return m_selectedDeviceId;
}

void GamepadManager::SetUnifiedDeviceRecognitionEnabled(bool enabled) {
    size_t clearedBindings = 0;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        if (m_unifiedDeviceRecognitionEnabled == enabled) {
            return;
        }

        m_unifiedDeviceRecognitionEnabled = enabled;
        m_unifiedRecognitionDegraded = false;
        if (!enabled) {
            for (int i = 0; i < 4; i++) {
                m_pairedSlots[i] = false;
            }
            for (auto& pair : m_hidDevices) {
                if (pair.second->GetXInputIndex() != -1 || pair.second->GetSteamInputHandle() != 0) {
                    ++clearedBindings;
                }
                pair.second->SetXInputIndex(-1);
                pair.second->SetSteamInputHandle(0);
            }
            for (auto& slot : m_xinputSlots) {
                if (slot) {
                    if (slot->GetSteamInputHandle() != 0) ++clearedBindings;
                    slot->SetSteamInputHandle(0);
                }
            }
            m_needsRepair = false;
        } else {
            m_needsRepair = true;
        }
        UpdateEffectiveRecognitionStateLocked();
    }

    char logBuf[192];
    snprintf(logBuf, sizeof(logBuf), "[DeviceBinding] Unified recognition %s; clearedBindings=%zu",
             enabled ? "enabled" : "disabled", clearedBindings);
    LogToFrontend(logBuf, "info");
}

bool GamepadManager::IsUnifiedDeviceRecognitionEnabled() const {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    return m_unifiedDeviceRecognitionEnabled;
}

bool GamepadManager::IsUnifiedDeviceRecognitionDegraded() const {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    return m_unifiedRecognitionDegraded;
}

void GamepadManager::UpdateEffectiveRecognitionStateLocked() {
    const bool enabled = m_unifiedDeviceRecognitionEnabled && !m_unifiedRecognitionDegraded;
    m_crossProtocolAssistsEnabled.store(enabled, std::memory_order_relaxed);
    GamepadHID::SetCrossProtocolAssistsEnabled(enabled);
}

void GamepadManager::SetDirectHIDMode(bool enabled) {
    std::vector<std::shared_ptr<GamepadHID>> devices;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        m_directHIDMode = enabled;
        devices.reserve(m_hidDevices.size());
        for (auto& pair : m_hidDevices) {
            devices.push_back(pair.second);
        }
    }

    // 对所有已连接的 HID 设备同步应用新模式。
    // StopDirectPoll()/StartDirectPoll() 可能等待后台线程，不要在持有 m_deviceMutex 时调用。
    for (const auto& device : devices) {
        if (enabled) {
            device->StartDirectPoll();
        } else {
            device->StopDirectPoll();
        }
    }
}

void GamepadManager::SetStatsOnlyMode(bool enabled) {
    std::vector<std::shared_ptr<GamepadHID>> devices;
    bool directHidMode = false;
    bool statsOnlyRawLatency = true;
    bool onlyOnStickChange = false;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        m_statsOnlyMode = enabled;
        directHidMode = m_directHIDMode;
        statsOnlyRawLatency = m_statsOnlyRawLatency;
        onlyOnStickChange = m_onlyOnStickChange;
        devices.reserve(m_hidDevices.size());
        for (auto& pair : m_hidDevices) {
            devices.push_back(pair.second);
        }
    }

    // 先在锁外停止所有 DirectPoll 线程，再切换模式。
    for (const auto& device : devices) {
        device->StopDirectPoll();
        device->SetStatsOnlyMode(enabled);
        device->SetStatsOnlyRawLatency(statsOnlyRawLatency);
        device->SetLatencyOnlyOnStickChange(onlyOnStickChange);
    }

    // 如果 DirectHID 已启用，以新模式重新启动
    if (directHidMode) {
        for (const auto& device : devices) {
            device->StartDirectPoll();
        }
    }
}

void GamepadManager::SetStatsOnlyRawLatency(bool enabled) {
    std::vector<std::shared_ptr<GamepadHID>> devices;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        m_statsOnlyRawLatency = enabled;
        devices.reserve(m_hidDevices.size());
        for (auto& pair : m_hidDevices) {
            devices.push_back(pair.second);
        }
    }

    for (const auto& device : devices) {
        device->SetStatsOnlyRawLatency(enabled);
    }
}

void GamepadManager::SetOnlyOnStickChange(bool enabled) {
    std::vector<std::shared_ptr<GamepadHID>> devices;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        m_onlyOnStickChange = enabled;
        devices.reserve(m_hidDevices.size());
        for (auto& pair : m_hidDevices) {
            devices.push_back(pair.second);
        }
    }

    for (const auto& device : devices) {
        device->SetLatencyOnlyOnStickChange(enabled);
    }
}

void GamepadManager::RemoveDevice(HANDLE hDevice) {
    std::shared_ptr<GamepadHID> removedDevice;
    std::string removedId;
    std::string removedName;
    uint16_t removedVid = 0;
    uint16_t removedPid = 0;
    int removedXInputSlot = -1;
    uint64_t removedSteamHandle = 0;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        ++m_hidDiscoveryGenerations[hDevice];
        m_loggedHidDiscoveryFailureGenerations.erase(hDevice);
        m_pendingHidInitializationReports.erase(hDevice);
        m_blockedHidDeviceGenerations.erase(hDevice);
        m_ignoredHidDeviceGenerations.erase(hDevice);
        if (m_blockedHidDevices.erase(hDevice) > 0) {
            m_forceListPushPending.store(true, std::memory_order_release);
        }
        m_activeHidTreeInfos.erase(hDevice);
        auto it = m_hidDevices.find(hDevice);
        if (it == m_hidDevices.end()) {
            return;
        }

        removedId = it->second->GetDevicePath();
        removedName = it->second->GetName();
        removedVid = it->second->GetVendorId();
        removedPid = it->second->GetProductId();
        removedSteamHandle = it->second->GetSteamInputHandle();

        // 销毁前先更新配对状态
        const int xidx = it->second->GetXInputIndex();
        removedXInputSlot = xidx;
        if (xidx >= 0 && xidx < 4) {
            m_pairedSlots[xidx] = false;
        }
        if (it->second->IsXInputIG()) {
            m_needsRepair = true;
        }

        removedDevice = std::move(it->second);
        m_hidDevices.erase(it);
        if (m_selectedDeviceId == removedId) {
            m_selectedDeviceId.clear();
        }
    }

    char logBuf[512];
    snprintf(logBuf, sizeof(logBuf),
             "[HID][Binding] Removed logical device: name=\"%s\", VID=%04X, PID=%04X, xinputSlot=%d, steamHandle=%llu",
             removedName.c_str(), removedVid, removedPid, removedXInputSlot, removedSteamHandle);
    LogToFrontend(logBuf, "warn");
    removedDevice.reset();
}

void GamepadManager::RequestHidReconcile() {
    m_hidReconcileRequested.store(true, std::memory_order_release);
}

bool GamepadManager::ReconcileHidDevices() {
    UINT numDevices = 0;
    if (GetRawInputDeviceList(nullptr, &numDevices, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1) {
        return false;
    }

    std::vector<RAWINPUTDEVICELIST> deviceList(numDevices);
    if (numDevices > 0 &&
        GetRawInputDeviceList(deviceList.data(), &numDevices, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1) {
        return false;
    }

    // enumeratedHidHandles 仅保存本次 GetRawInputDeviceList 原始枚举结果，专用于末尾补扫新设备；
    // liveHidHandles 额外合并锁外二次校验确认存活的已知句柄，专用于已有条目的保留/剔除判断。
    std::unordered_set<void*> enumeratedHidHandles;
    enumeratedHidHandles.reserve(numDevices);
    for (UINT i = 0; i < numDevices; ++i) {
        if (deviceList[i].dwType == RIM_TYPEHID && deviceList[i].hDevice != nullptr) {
            enumeratedHidHandles.insert(deviceList[i].hDevice);
        }
    }
    std::unordered_set<void*> liveHidHandles = enumeratedHidHandles;

    struct MissingHidCandidate {
        void* handle = nullptr;
        std::string normalizedPath;
        uint16_t vid = 0;
        uint16_t pid = 0;
    };
    std::vector<MissingHidCandidate> missingHidCandidates;

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        for (const auto& pair : m_hidDevices) {
            if (liveHidHandles.find(pair.first) == liveHidHandles.end()) {
                missingHidCandidates.push_back({
                    pair.first,
                    NormalizeDevicePathForCompare(pair.second->GetDevicePath()),
                    pair.second->GetVendorId(),
                    pair.second->GetProductId()
                });
            }
        }
        for (const auto& pair : m_blockedHidDevices) {
            if (liveHidHandles.find(pair.first) == liveHidHandles.end()) {
                missingHidCandidates.push_back({
                    pair.first,
                    NormalizeDevicePathForCompare(pair.second.treeInfo.devicePath),
                    pair.second.treeInfo.vendorId,
                    pair.second.treeInfo.productId
                });
            }
        }
    }

    // 锁外执行二次存活性探测，避免在 m_deviceMutex 内调用系统/PnP 查询。
    for (const auto& candidate : missingHidCandidates) {
        if (IsRawInputHidHandleStillAlive(
                static_cast<HANDLE>(candidate.handle),
                candidate.normalizedPath,
                candidate.vid,
                candidate.pid)) {
            liveHidHandles.insert(candidate.handle);
        }
    }

    struct StaleEntry {
        void* handle = nullptr;
        std::string name;
        std::shared_ptr<GamepadHID> device;
    };
    std::vector<StaleEntry> staleDevices;

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        for (auto it = m_hidDevices.begin(); it != m_hidDevices.end();) {
            if (liveHidHandles.find(it->first) == liveHidHandles.end()) {
                const int xidx = it->second->GetXInputIndex();
                if (xidx >= 0 && xidx < 4) {
                    m_pairedSlots[xidx] = false;
                }
                if (m_selectedDeviceId == it->second->GetDevicePath()) {
                    m_selectedDeviceId.clear();
                }
                ++m_hidDiscoveryGenerations[it->first];
                m_loggedHidDiscoveryFailureGenerations.erase(it->first);
                m_pendingHidInitializationReports.erase(it->first);
                m_activeHidTreeInfos.erase(it->first);
                staleDevices.push_back({ it->first, it->second->GetName(), std::move(it->second) });
                it = m_hidDevices.erase(it);
                m_needsRepair = true;
            } else {
                ++it;
            }
        }

        // 同步清理已断开的屏蔽/忽略句柄缓存，防止旧记录堆积
        bool blockedPruned = false;
        for (auto it = m_blockedHidDevices.begin(); it != m_blockedHidDevices.end();) {
            if (liveHidHandles.find(it->first) == liveHidHandles.end()) {
                m_blockedHidDeviceGenerations.erase(it->first);
                it = m_blockedHidDevices.erase(it);
                blockedPruned = true;
            } else {
                ++it;
            }
        }
        if (blockedPruned) {
            m_forceListPushPending.store(true, std::memory_order_release);
        }
        for (auto it = m_ignoredHidDeviceGenerations.begin(); it != m_ignoredHidDeviceGenerations.end();) {
            if (liveHidHandles.find(it->first) == liveHidHandles.end()) {
                it = m_ignoredHidDeviceGenerations.erase(it);
            } else {
                ++it;
            }
        }
    }

    // 锁外停止并释放僵尸 HID 设备
    for (auto& stale : staleDevices) {
        char logBuf[384];
        snprintf(logBuf, sizeof(logBuf),
                 "[HID][Reconcile] Pruned stale device handle=%p: name=\"%s\"",
                 stale.handle, stale.name.c_str());
        LogToFrontend(logBuf, "warn");
        stale.device->StopDirectPoll();
        stale.device.reset();
    }

    // 补扫可能漏掉 GIDC_ARRIVAL 通知的原始枚举 HID 句柄（不回灌二次校验的已知句柄，避免并发移除后误重扫）
    for (void* handle : enumeratedHidHandles) {
        QueueDeviceDiscovery(static_cast<HANDLE>(handle));
    }

    return !staleDevices.empty();
}

void GamepadManager::ForceResetDevices() {
    std::vector<std::shared_ptr<GamepadHID>> removedHidDevices;

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        // 递增全部已知句柄的代次，作废任何并发执行中的旧发现任务。
        for (auto& pair : m_hidDiscoveryGenerations) {
            ++pair.second;
        }

        removedHidDevices.reserve(m_hidDevices.size());
        for (auto& pair : m_hidDevices) {
            if (m_hidDiscoveryGenerations.find(pair.first) == m_hidDiscoveryGenerations.end()) {
                m_hidDiscoveryGenerations[pair.first] = 1;
            }
            removedHidDevices.push_back(std::move(pair.second));
        }
        m_hidDevices.clear();
        m_activeHidTreeInfos.clear();
        m_blockedHidDeviceGenerations.clear();
        m_ignoredHidDeviceGenerations.clear();
        m_blockedHidDevices.clear();
        m_pendingHidDiscoveryQueue.clear();
        m_pendingHidDiscoveryGenerations.clear();
        m_loggedHidDiscoveryFailureGenerations.clear();
        m_pendingHidInitializationReports.clear();

        for (size_t i = 0; i < 4; ++i) {
            m_xinputSlots[i].reset();
            m_pairedSlots[i] = false;
        }
        m_gameInputDevices.clear();
        m_activeGameInputTreeInfos.clear();
        m_blockedGameInputDevices.clear();
        m_steamInputDevices.clear();
        m_blockedSteamInputDevices.clear();
        m_blockedXInputDevices.clear();
        m_linkedBlockedXInputSlots.clear();
        m_selectedDeviceId.clear();

        m_unifiedRecognitionDegraded = false;
        UpdateEffectiveRecognitionStateLocked();

        m_needsRepair = true;
        m_initialHidScanPending = true;
        m_hidReconcileRequested.store(true, std::memory_order_release);
        // 等待 MonitorThread 完成本轮重扫与配对后再统一推送最终列表，避免先推空列表导致 UI 闪烁卸载。
        m_forceListPushPending.store(true, std::memory_order_release);
    }

    for (auto& dev : removedHidDevices) {
        dev->StopDirectPoll();
        dev.reset();
    }

    char logBuf[256];
    snprintf(logBuf, sizeof(logBuf),
             "[DeviceManager] Forced device reset completed; cleared %zu HID device(s) and queued full rescan.",
             removedHidDevices.size());
    LogToFrontend(logBuf, "info");
}

std::shared_ptr<GamepadHID> GamepadManager::GetHIDDevice(HANDLE handle) {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    auto it = m_hidDevices.find(handle);
    return it != m_hidDevices.end() ? it->second : nullptr;
}

bool GamepadManager::IsXInputAvailable() const {
    return GamepadXInput::InitializeAPI();
}

void GamepadManager::StartMonitor(HWND notifyHwnd) {
    m_notifyHwnd = notifyHwnd;
    if (!m_monitorThread) {
        m_monitorThread = std::make_unique<WorkerThread>(
            [this]() { MonitorUpdate(); }, 
            100, // 100ms polling interval
            "MonitorThread"
        );
        m_monitorThread->Start();
    }
}

void GamepadManager::StopMonitor() {
    if (m_monitorThread) {
        m_monitorThread->Stop();
        m_monitorThread.reset();
    }
}

void GamepadManager::MonitorUpdate() {
    QueueInitialHidScan();
    bool listChanged = false;

    const bool reconcileNow = m_hidReconcileRequested.exchange(false, std::memory_order_acq_rel) ||
                              (++m_hidReconcileTickCounter >= kHidReconcileIntervalTicks);
    if (reconcileNow) {
        m_hidReconcileTickCounter = 0;
        if (ReconcileHidDevices()) {
            listChanged = true;
        }
    }

    ProcessPendingDeviceDiscovery();

    std::vector<std::pair<std::string, std::string>> lifecycleLogs;
    HWND notifyHwnd = nullptr;
    const bool xinputAvailable = IsXInputAvailable();
    const auto steamControllers = SteamService().GetControllers();
    bool gameInputSplitMode = false;
    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        gameInputSplitMode = !m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed);
    }
    const auto gameInputSnapshots = gameInputSplitMode
        ? g_gameInputHelper.GetDeviceSnapshots()
        : std::vector<GameInputHelper::DeviceSnapshot>{};
    const auto filterRules = SettingsManager::Get().GetDeviceFilterRules();
    std::unordered_map<std::string, DeviceTreeInfo> gameInputTreeInfos;
    if (!gameInputSnapshots.empty()) {
        std::unordered_set<std::string> activeCacheKeys;
        for (const auto& snapshot : gameInputSnapshots) {
            if (snapshot.id.empty()) continue;
            const std::string cacheKey = snapshot.id + "|" + snapshot.pnpPath;
            activeCacheKeys.insert(cacheKey);
            auto cachedIt = m_gameInputTreeCache.find(cacheKey);
            if (cachedIt == m_gameInputTreeCache.end()) {
                cachedIt = m_gameInputTreeCache.emplace(
                    cacheKey,
                    DeviceFilter::QueryDeviceTreeInfoByPnpPath(
                        snapshot.pnpPath, snapshot.vendorId, snapshot.productId)).first;
            }
            gameInputTreeInfos.emplace(snapshot.id, cachedIt->second);
        }
        for (auto it = m_gameInputTreeCache.begin(); it != m_gameInputTreeCache.end();) {
            if (activeCacheKeys.find(it->first) == activeCacheKeys.end()) {
                it = m_gameInputTreeCache.erase(it);
            } else {
                ++it;
            }
        }
    } else {
        m_gameInputTreeCache.clear();
    }
    // GameInput 首次异步枚举可能晚于 HID 设备出现；端点集合变化后必须重推设备列表，
    // 否则扳机震动等能力会一直显示为不支持，直到用户手动切换协议触发另一次推送。
    const uint64_t gameInputDeviceSetGeneration = g_gameInputHelper.GetDeviceSetGeneration();
    if (gameInputDeviceSetGeneration != m_lastGameInputDeviceSetGeneration) {
        m_lastGameInputDeviceSetGeneration = gameInputDeviceSetGeneration;
        listChanged = true;
    }
    std::array<bool, 4> connected{};
    std::array<bool, 4> needsCreate{};
    std::array<std::shared_ptr<IGamepad>, 4> createdSlots;

    if (xinputAvailable) {
        for (DWORD i = 0; i < 4; i++) {
            connected[i] = GamepadXInput::CheckConnection(i);
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        notifyHwnd = m_notifyHwnd;
        if (xinputAvailable) {
            for (size_t i = 0; i < connected.size(); ++i) {
                if (connected[i]) {
                    if (!m_xinputSlots[i]) {
                        needsCreate[i] = true;
                    }
                } else if (m_xinputSlots[i]) {
                    lifecycleLogs.emplace_back(
                        "[XInput][Scan] Slot disconnected: index=" + std::to_string(i),
                        "warn");
                    m_xinputSlots[i].reset();
                    m_linkedBlockedXInputSlots.erase(static_cast<int>(i));
                    m_blockedXInputDevices.erase(static_cast<int>(i));
                    listChanged = true;
                    m_needsRepair = true;
                }
            }
        }
    }

    if (xinputAvailable) {
        for (size_t i = 0; i < needsCreate.size(); ++i) {
            if (needsCreate[i]) {
                createdSlots[i] = std::make_shared<GamepadXInput>(static_cast<DWORD>(i));
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        notifyHwnd = m_notifyHwnd;
        for (size_t i = 0; i < createdSlots.size(); ++i) {
            if (createdSlots[i] && !m_xinputSlots[i]) {
                m_xinputSlots[i] = std::move(createdSlots[i]);
                lifecycleLogs.emplace_back(
                    "[XInput][Binding] Published slot: index=" + std::to_string(i) +
                    ", identity=logical-port-only",
                    "info");
                SteamService().UnlockAchievement("ACH_CTR_CONNECTED");
                listChanged = true;
                m_needsRepair = true;
            }
        }

    }

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        notifyHwnd = m_notifyHwnd;
        SyncXInputBlockedStateLocked(filterRules, listChanged);

        if (!m_unifiedDeviceRecognitionEnabled) {
            for (int i = 0; i < 4; i++) {
                if (m_pairedSlots[i]) {
                    m_pairedSlots[i] = false;
                    listChanged = true;
                }
            }
            for (auto& pair : m_hidDevices) {
                if (pair.second->GetXInputIndex() != -1) {
                    pair.second->SetXInputIndex(-1);
                    listChanged = true;
                }
            }
            m_needsRepair = false;
        } else {
            // HID-XInput 配对逻辑：将底层 HID（高频摇杆）与 XInput（独立扳机/震动）聚合为逻辑上的完整手柄。
            bool expected = true;
            if (m_needsRepair.compare_exchange_strong(expected, false)) {

                // 收集所有 XInput 兼容的 HID 设备
                std::vector<GamepadHID*> xinputHids;
                std::unordered_map<GamepadHID*, int> prevPairings;
                for (auto& pair : m_hidDevices) {
                    if (pair.second->IsXInputIG()) {
                        xinputHids.push_back(pair.second.get());
                        prevPairings.emplace(pair.second.get(), pair.second->GetXInputIndex());
                        pair.second->SetXInputIndex(-1); // 暂时重置，准备重新匹配
                    }
                }

                std::unordered_map<GamepadHID*, const char*> pairingMethods;

                size_t liveSlots = 0;
                for (int i = 0; i < 4; ++i) {
                    if (m_xinputSlots[i] && m_xinputSlots[i]->IsConnected() && !IsXInputSlotBlockedLocked(i)) {
                        ++liveSlots;
                    }
                }
                lifecycleLogs.emplace_back(
                    "[XInput][Match] Repair pass: hidCandidates=" + std::to_string(xinputHids.size()) +
                    ", liveSlots=" + std::to_string(liveSlots),
                    "debug");

                // Pair by elimination only when the entire system 仅存在 1 个 HID 候选与 1 个活跃 XInput 槽位时使用；
                // XInput 未公开可区分多只同款手柄的 PnP 标识。
                std::vector<GamepadHID*> unmatchedHids;
                std::vector<int> unmatchedSlots;
                for (auto* hid : xinputHids) {
                    if (hid->GetXInputIndex() == -1) unmatchedHids.push_back(hid);
                }
                for (int i = 0; i < 4; ++i) {
                    if (m_xinputSlots[i] && m_xinputSlots[i]->IsConnected() && !IsXInputSlotBlockedLocked(i)) {
                        unmatchedSlots.push_back(i);
                    }
                }
                if (xinputHids.size() == 1 && liveSlots == 1 &&
                    unmatchedHids.size() == 1 && unmatchedSlots.size() == 1) {
                    unmatchedHids.front()->SetXInputIndex(unmatchedSlots.front());
                    unmatchedHids.front()->SetPairingMethod("UniqueFallback");
                    pairingMethods[unmatchedHids.front()] = "UniqueFallback";
                }

                const bool degraded =
                    !unmatchedHids.empty() && !unmatchedSlots.empty() &&
                    !(xinputHids.size() == 1 && liveSlots == 1);
                if (m_unifiedRecognitionDegraded != degraded) {
                    m_unifiedRecognitionDegraded = degraded;
                    UpdateEffectiveRecognitionStateLocked();
                    listChanged = true;
                    lifecycleLogs.emplace_back(
                        degraded
                            ? "[DeviceBinding] Auto protocol binding is ambiguous; temporarily using protocol-separated devices."
                            : "[DeviceBinding] Auto protocol binding recovered; unified recognition resumed.",
                        degraded ? "warn" : "info");
                }

                for (size_t i = 0; i < xinputHids.size(); i++) {
                    GamepadHID* hid = xinputHids[i];
                    const int oldSlot = prevPairings.at(hid);
                    const int newSlot = hid->GetXInputIndex();
                    if (newSlot != oldSlot) {
                        listChanged = true;
                        const auto method = pairingMethods.find(hid);
                        char pairLog[384];
                        snprintf(pairLog, sizeof(pairLog),
                                 "[XInput][Binding] HID binding changed: name=\"%s\", VID=%04X, PID=%04X, oldSlot=%d, newSlot=%d, method=%s",
                                 hid->GetName().c_str(), hid->GetVendorId(), hid->GetProductId(),
                                 oldSlot, newSlot, method != pairingMethods.end() ? method->second : "None");
                        lifecycleLogs.emplace_back(pairLog, newSlot >= 0 ? "info" : "warn");
                    } else if (newSlot == -1 && liveSlots > 0) {
                        char matchLog[320];
                        snprintf(matchLog, sizeof(matchLog),
                                 "[XInput][Match] HID candidate remained unmatched: name=\"%s\", VID=%04X, PID=%04X, liveSlots=%zu",
                                 hid->GetName().c_str(), hid->GetVendorId(), hid->GetProductId(), liveSlots);
                        lifecycleLogs.emplace_back(matchLog, "debug");
                    }
                }

                // 更新配对缓存表供 GetAllDevices() 使用，避免内层 O(n) 查找
                for (int i = 0; i < 4; i++) m_pairedSlots[i] = false;
                for (const auto& pair : m_hidDevices) {
                    int idx = pair.second->GetXInputIndex();
                    if (idx >= 0 && idx < 4) m_pairedSlots[idx] = true;
                }

                // 自动迁移：若当前选中 XInput 槽位已配对 HID，则自动切至 HID 设备以保留回报率统计与 UI 一致性
                if (!m_selectedDeviceId.empty() && m_selectedDeviceId.find("XInput\\User") == 0) {
                    int slot = m_selectedDeviceId.back() - '0';
                    for (auto& pair : m_hidDevices) {
                        if (pair.second->GetXInputIndex() == slot && slot >= 0 && slot < 4) {
                            lifecycleLogs.emplace_back(
                                "[DeviceBinding] Active selection migrated from XInput slot " + std::to_string(slot) +
                                " to HID device \"" + pair.second->GetName() + "\".",
                                "debug");
                            m_selectedDeviceId = pair.second->GetDevicePath();
                            listChanged = true;
                            break;
                        }
                    }
                }
            }
        }

        // 先同步 GameInput，确保跨协议容器屏蔽表在本轮同步中即对 SteamInput 生效
        if (SyncGameInputDevices(gameInputSnapshots, gameInputTreeInfos, filterRules, lifecycleLogs)) {
            listChanged = true;
        }

        if (SyncSteamInputDevices(steamControllers, filterRules, lifecycleLogs)) {
            listChanged = true;
        }
    }

    for (const auto& [message, level] : lifecycleLogs) {
        LogToFrontend(message, level);
    }

    if (m_forceListPushPending.exchange(false, std::memory_order_acq_rel)) {
        listChanged = true;
    }

    if (listChanged && notifyHwnd) {
        PostMessage(notifyHwnd, WM_APP + 2, 0, 0);
    }
}

IGamepad* GamepadManager::TryFindLocalDeviceForSteamController(const SteamControllerInfo& info) const {
    if (!info.IsValid()) {
        return nullptr;
    }

    if (info.gamepadIndex >= 0 && info.gamepadIndex < 4) {
        for (const auto& pair : m_hidDevices) {
            if (pair.second->GetResolvedXInputIndex() == info.gamepadIndex) {
                return pair.second.get();
            }
        }

        if (m_xinputSlots[info.gamepadIndex] && m_xinputSlots[info.gamepadIndex]->IsConnected() &&
            !IsXInputSlotBlockedLocked(info.gamepadIndex)) {
            return m_xinputSlots[info.gamepadIndex].get();
        }
    }

    IGamepad* uniqueCandidate = nullptr;
    int matchCount = 0;
    for (const auto& pair : m_hidDevices) {
        if (SteamTypeLikelyMatchesDevice(info, *pair.second)) {
            uniqueCandidate = pair.second.get();
            ++matchCount;
        }
    }
    for (int i = 0; i < 4; ++i) {
        const auto& slot = m_xinputSlots[i];
        if (slot && slot->IsConnected() && !IsXInputSlotBlockedLocked(i) && SteamTypeLikelyMatchesDevice(info, *slot)) {
            uniqueCandidate = slot.get();
            ++matchCount;
        }
    }

    return matchCount == 1 ? uniqueCandidate : nullptr;
}

std::unordered_map<std::string, std::string> GamepadManager::CollectBlockedContainersLocked() const {
    std::unordered_map<std::string, std::string> containers;
    for (const auto& pair : m_blockedHidDevices) {
        if (pair.second.propagateToContainer && !pair.second.treeInfo.containerIdStr.empty()) {
            containers.emplace(pair.second.treeInfo.containerIdStr, pair.second.matchedRuleId);
        }
    }
    for (const auto& pair : m_blockedGameInputDevices) {
        if (pair.second.propagateToContainer && !pair.second.treeInfo.containerIdStr.empty()) {
            containers.emplace(pair.second.treeInfo.containerIdStr, pair.second.matchedRuleId);
        }
    }
    return containers;
}

bool GamepadManager::IsXInputSlotBlockedLocked(int slotIndex) const {
    return m_blockedXInputDevices.find(slotIndex) != m_blockedXInputDevices.end();
}

void GamepadManager::SyncXInputBlockedStateLocked(
    const std::vector<DeviceFilterRule>& filterRules,
    bool& changed) {
    const bool unifiedEffective = m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed);

    // 清理已失效的联动 XInput 屏蔽（槽位断开、源规则已关闭/删除或退出统一模式）
    for (auto it = m_linkedBlockedXInputSlots.begin(); it != m_linkedBlockedXInputSlots.end();) {
        const int slot = it->first;
        const bool slotLive = slot >= 0 && slot < 4 && m_xinputSlots[slot] && m_xinputSlots[slot]->IsConnected();
        if (!unifiedEffective || !slotLive || !HasEnabledRuleId(filterRules, it->second)) {
            it = m_linkedBlockedXInputSlots.erase(it);
        } else {
            ++it;
        }
    }

    std::unordered_map<int, BlockedDeviceRecord> nextBlocked;
    for (int i = 0; i < 4; ++i) {
        if (!m_xinputSlots[i] || !m_xinputSlots[i]->IsConnected()) continue;

        const DeviceTreeInfo xinputTree = BuildXInputTreeInfo(i);
        const DeviceFilterRule* directRule = DeviceFilter::FindMatchingRule(xinputTree, filterRules);
        if (directRule != nullptr) {
            BlockedDeviceRecord rec;
            rec.protocol = "XInput";
            rec.displayName = m_xinputSlots[i]->GetName();
            rec.matchedRuleId = directRule->id;
            rec.blockReason = "direct";
            rec.propagateToContainer = false;
            rec.treeInfo = xinputTree;
            nextBlocked[i] = std::move(rec);
            if (m_selectedDeviceId == m_xinputSlots[i]->GetDevicePath()) {
                m_selectedDeviceId.clear();
            }
            continue;
        }

        auto linkedIt = m_linkedBlockedXInputSlots.find(i);
        if (linkedIt != m_linkedBlockedXInputSlots.end() && !m_pairedSlots[i]) {
            BlockedDeviceRecord rec;
            rec.protocol = "XInput";
            rec.displayName = m_xinputSlots[i]->GetName();
            rec.matchedRuleId = linkedIt->second;
            rec.blockReason = "xinput_linked";
            rec.propagateToContainer = false;
            rec.treeInfo = xinputTree;
            nextBlocked[i] = std::move(rec);
            if (m_selectedDeviceId == m_xinputSlots[i]->GetDevicePath()) {
                m_selectedDeviceId.clear();
            }
        }
    }

    bool blockedChanged = nextBlocked.size() != m_blockedXInputDevices.size();
    if (!blockedChanged) {
        for (const auto& pair : nextBlocked) {
            auto oldIt = m_blockedXInputDevices.find(pair.first);
            if (oldIt == m_blockedXInputDevices.end() ||
                oldIt->second.matchedRuleId != pair.second.matchedRuleId ||
                oldIt->second.blockReason != pair.second.blockReason) {
                blockedChanged = true;
                break;
            }
        }
    }
    if (blockedChanged) {
        m_blockedXInputDevices = std::move(nextBlocked);
        m_needsRepair = true;
        changed = true;
    }
}

bool GamepadManager::SyncSteamInputDevices(
    const std::vector<SteamControllerInfo>& controllers,
    const std::vector<DeviceFilterRule>& filterRules,
    std::vector<std::pair<std::string, std::string>>& lifecycleLogs) {
    std::unordered_set<uint64_t> liveHandles;
    std::unordered_map<uint64_t, SteamControllerInfo> liveControllers;
    const auto blockedContainers = CollectBlockedContainersLocked();
    std::unordered_map<uint64_t, BlockedDeviceRecord> nextBlockedSteam;
    bool changed = false;
    const bool unifiedRecognitionEffective = m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed);

    for (const auto& controller : controllers) {
        if (!controller.IsValid()) {
            continue;
        }
        DeviceTreeInfo steamTree = BuildSteamInputTreeInfo(controller.handle, controller.typeId, controller.typeName);
        std::string matchedRuleId;
        bool crossProtocolLinked = false;
        bool propagateToContainer = false;
        bool isBlocked = DeviceFilter::MatchesCrossProtocolBlock(
            GUID_NULL, 0, 0, &steamTree, filterRules, blockedContainers,
            &matchedRuleId, &crossProtocolLinked, &propagateToContainer);
        std::string blockReason = crossProtocolLinked ? "container_linked" : "direct";

        // 若该 SteamInput 控制器对应的 XInput 槽位已被屏蔽，同步联动屏蔽
        if (!isBlocked && controller.gamepadIndex >= 0 && controller.gamepadIndex < 4) {
            auto blockedXIt = m_blockedXInputDevices.find(controller.gamepadIndex);
            if (blockedXIt != m_blockedXInputDevices.end()) {
                isBlocked = true;
                matchedRuleId = blockedXIt->second.matchedRuleId;
                blockReason = "xinput_linked";
            }
        }

        if (isBlocked) {
            BlockedDeviceRecord rec;
            rec.protocol = "SteamInput";
            rec.displayName = controller.typeName.empty() ? "Steam Input Controller" : controller.typeName;
            rec.matchedRuleId = matchedRuleId;
            rec.blockReason = blockReason;
            rec.propagateToContainer = false;
            rec.treeInfo = std::move(steamTree);
            nextBlockedSteam[controller.handle] = std::move(rec);
            continue;
        }
        liveHandles.insert(controller.handle);
        liveControllers.emplace(controller.handle, controller);

        if (unifiedRecognitionEffective) {
            if (IGamepad* localDevice = TryFindLocalDeviceForSteamController(controller)) {
                if (localDevice->GetSteamInputHandle() != controller.handle) {
                    changed = true;
                    char logBuf[384];
                    snprintf(logBuf, sizeof(logBuf),
                             "[SteamInput][Binding] Bound controller: handle=%llu, type=\"%s\", gamepadIndex=%d, local=\"%s\"",
                             controller.handle, controller.typeName.c_str(), controller.gamepadIndex,
                             localDevice->GetName().c_str());
                    lifecycleLogs.emplace_back(logBuf, "info");
                }
                localDevice->SetSteamInputHandle(controller.handle);
                changed = m_steamInputDevices.erase(controller.handle) > 0 || changed;
                continue;
            }
        }

        if (!unifiedRecognitionEffective) {
            auto it = m_steamInputDevices.find(controller.handle);
            if (it == m_steamInputDevices.end()) {
                m_steamInputDevices.emplace(
                    controller.handle,
                    std::make_shared<GamepadSteamInput>(controller));
                char logBuf[320];
                snprintf(logBuf, sizeof(logBuf),
                         "[SteamInput][Binding] Published standalone device: handle=%llu, type=\"%s\", gamepadIndex=%d, unified=false",
                         controller.handle, controller.typeName.c_str(), controller.gamepadIndex);
                lifecycleLogs.emplace_back(logBuf, "info");
                changed = true;
            } else {
                it->second->UpdateInfo(controller);
            }
            continue;
        }

        auto it = m_steamInputDevices.find(controller.handle);
        if (it == m_steamInputDevices.end()) {
            m_steamInputDevices.emplace(
                controller.handle,
                std::make_shared<GamepadSteamInput>(controller));
            char logBuf[320];
            snprintf(logBuf, sizeof(logBuf),
                     "[SteamInput][Match] No local match; published standalone device: handle=%llu, type=\"%s\", gamepadIndex=%d",
                     controller.handle, controller.typeName.c_str(), controller.gamepadIndex);
            lifecycleLogs.emplace_back(logBuf, "info");
            changed = true;
        } else {
            it->second->UpdateInfo(controller);
        }
    }

    for (auto it = m_steamInputDevices.begin(); it != m_steamInputDevices.end();) {
        auto liveController = liveControllers.find(it->first);
        const bool missing = liveController == liveControllers.end();
        const bool mergedIntoLocal =
            unifiedRecognitionEffective &&
            !missing &&
            TryFindLocalDeviceForSteamController(liveController->second) != nullptr;
        if (missing || mergedIntoLocal) {
            char logBuf[256];
            snprintf(logBuf, sizeof(logBuf),
                     "[SteamInput][Binding] Removed standalone device: handle=%llu, reason=%s",
                     it->first, missing ? "disconnected" : "merged-with-local");
            lifecycleLogs.emplace_back(logBuf, missing ? "warn" : "debug");
            if (m_selectedDeviceId == it->second->GetDevicePath()) {
                m_selectedDeviceId.clear();
            }
            it = m_steamInputDevices.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }

    auto clearStaleSteamHandle = [&](IGamepad& device) {
        const uint64_t handle = device.GetSteamInputHandle();
        if (handle != 0 && liveHandles.find(handle) == liveHandles.end()) {
            char logBuf[320];
            snprintf(logBuf, sizeof(logBuf),
                     "[SteamInput][Binding] Cleared stale local binding: handle=%llu, local=\"%s\"",
                     handle, device.GetName().c_str());
            lifecycleLogs.emplace_back(logBuf, "warn");
            device.SetSteamInputHandle(0);
            changed = true;
        }
    };
    for (const auto& pair : m_hidDevices) {
        if (!unifiedRecognitionEffective && pair.second->GetSteamInputHandle() != 0) {
            pair.second->SetSteamInputHandle(0);
            changed = true;
            continue;
        }
        clearStaleSteamHandle(*pair.second);
    }
    for (const auto& slot : m_xinputSlots) {
        if (slot) {
            if (!unifiedRecognitionEffective && slot->GetSteamInputHandle() != 0) {
                slot->SetSteamInputHandle(0);
                changed = true;
                continue;
            }
            clearStaleSteamHandle(*slot);
        }
    }

    bool blockedSteamChanged = nextBlockedSteam.size() != m_blockedSteamInputDevices.size();
    if (!blockedSteamChanged) {
        for (const auto& pair : nextBlockedSteam) {
            auto oldIt = m_blockedSteamInputDevices.find(pair.first);
            if (oldIt == m_blockedSteamInputDevices.end() ||
                oldIt->second.matchedRuleId != pair.second.matchedRuleId ||
                oldIt->second.blockReason != pair.second.blockReason) {
                blockedSteamChanged = true;
                break;
            }
        }
    }
    if (blockedSteamChanged) {
        m_blockedSteamInputDevices = std::move(nextBlockedSteam);
        changed = true;
    }

    return changed;
}

bool GamepadManager::SyncGameInputDevices(
    const std::vector<GameInputHelper::DeviceSnapshot>& snapshots,
    const std::unordered_map<std::string, DeviceTreeInfo>& snapshotTreeInfos,
    const std::vector<DeviceFilterRule>& filterRules,
    std::vector<std::pair<std::string, std::string>>& lifecycleLogs) {
    if (m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed)) {
        const bool hadBlocked = !m_blockedGameInputDevices.empty();
        m_blockedGameInputDevices.clear();
        m_activeGameInputTreeInfos.clear();
        const bool hadDevices = !m_gameInputDevices.empty();
        if (hadDevices) {
            for (const auto& pair : m_gameInputDevices) {
                if (m_selectedDeviceId == pair.second->GetDevicePath()) {
                    m_selectedDeviceId.clear();
                    break;
                }
            }
            m_gameInputDevices.clear();
        }
        return hadDevices || hadBlocked;
    }

    std::unordered_set<std::string> liveIds;
    const auto blockedContainers = CollectBlockedContainersLocked();
    std::unordered_map<std::string, BlockedDeviceRecord> nextBlockedGameInput;
    bool changed = false;

    for (const auto& snapshot : snapshots) {
        if (snapshot.id.empty() || IsNullGuid(snapshot.containerId)) {
            continue;
        }

        const auto treeIt = snapshotTreeInfos.find(snapshot.id);
        const DeviceTreeInfo* treePtr = treeIt != snapshotTreeInfos.end() ? &treeIt->second : nullptr;
        std::string matchedRuleId;
        bool crossProtocolLinked = false;
        bool propagateToContainer = false;
        if (DeviceFilter::MatchesCrossProtocolBlock(
                snapshot.containerId, snapshot.vendorId, snapshot.productId,
                treePtr, filterRules, blockedContainers,
                &matchedRuleId, &crossProtocolLinked, &propagateToContainer)) {
            BlockedDeviceRecord rec;
            rec.protocol = "GameInput";
            rec.displayName = snapshot.displayName.empty() ? "GameInput Device" : snapshot.displayName;
            rec.matchedRuleId = matchedRuleId;
            rec.blockReason = crossProtocolLinked ? "container_linked" : "direct";
            rec.propagateToContainer = propagateToContainer;
            if (treePtr) {
                rec.treeInfo = *treePtr;
            } else {
                rec.treeInfo.vendorId = snapshot.vendorId;
                rec.treeInfo.productId = snapshot.productId;
                rec.treeInfo.containerId = snapshot.containerId;
                rec.treeInfo.containerIdStr = DeviceFilter::FormatCompactGuid(snapshot.containerId);
            }
            nextBlockedGameInput[snapshot.id] = std::move(rec);
            continue;
        }

        if (treePtr) {
            m_activeGameInputTreeInfos[snapshot.id] = *treePtr;
        }
        liveIds.insert(snapshot.id);
        auto it = m_gameInputDevices.find(snapshot.id);
        if (it == m_gameInputDevices.end()) {
            m_gameInputDevices.emplace(
                snapshot.id,
                std::make_shared<GamepadGameInput>(snapshot));
            char logBuf[512];
            snprintf(logBuf, sizeof(logBuf),
                     "[GameInput][Binding] Published split-mode device: name=\"%s\", id=%s, VID=%04X, PID=%04X, inputKinds=0x%X",
                     snapshot.displayName.c_str(), snapshot.id.c_str(), snapshot.vendorId, snapshot.productId,
                     static_cast<unsigned>(snapshot.supportedInput));
            lifecycleLogs.emplace_back(logBuf, "info");
            changed = true;
        } else {
            it->second->UpdateSnapshot(snapshot);
        }
    }

    for (auto it = m_gameInputDevices.begin(); it != m_gameInputDevices.end();) {
        if (liveIds.find(it->first) == liveIds.end()) {
            lifecycleLogs.emplace_back(
                "[GameInput][Binding] Removed split-mode device: name=\"" +
                it->second->GetName() + "\", id=" + it->first,
                "warn");
            if (m_selectedDeviceId == it->second->GetDevicePath()) {
                m_selectedDeviceId.clear();
            }
            m_activeGameInputTreeInfos.erase(it->first);
            it = m_gameInputDevices.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }

    bool blockedGameInputChanged = nextBlockedGameInput.size() != m_blockedGameInputDevices.size();
    if (!blockedGameInputChanged) {
        for (const auto& pair : nextBlockedGameInput) {
            auto oldIt = m_blockedGameInputDevices.find(pair.first);
            if (oldIt == m_blockedGameInputDevices.end() ||
                oldIt->second.matchedRuleId != pair.second.matchedRuleId ||
                oldIt->second.blockReason != pair.second.blockReason) {
                blockedGameInputChanged = true;
                break;
            }
        }
    }
    if (blockedGameInputChanged) {
        m_blockedGameInputDevices = std::move(nextBlockedGameInput);
        changed = true;
    }

    return changed;
}

std::shared_ptr<IGamepad> GamepadManager::GetActiveDevice() {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    return GetActiveDeviceLocked();
}

std::shared_ptr<IGamepad> GamepadManager::GetActiveDeviceLocked() {
    // 选择优先级：1. 用户当前选定设备 -> 2. HID 设备（保证回报率统计）-> 3. XInput -> 4. GameInput -> 5. Steam Input
    // 直接遍历成员而不构造临时向量；未找到时不清除 m_selectedDeviceId，以便设备重连后自动恢复选择。
    if (!m_selectedDeviceId.empty()) {
        for (const auto& pair : m_hidDevices) {
            if (pair.second->GetDevicePath() == m_selectedDeviceId)
                return pair.second;
        }
        for (int i = 0; i < 4; i++) {
            if (m_xinputSlots[i] && m_xinputSlots[i]->IsConnected() &&
                !IsXInputSlotBlockedLocked(i) &&
                m_xinputSlots[i]->GetDevicePath() == m_selectedDeviceId) {
                // 若该 XInput 槽位已配对 HID 设备，自动升级返回 HID 实例以支持回报率统计
                if (m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed)) {
                    for (const auto& hidPair : m_hidDevices) {
                        if (hidPair.second->GetXInputIndex() == i) {
                            return hidPair.second;
                        }
                    }
                }
                return m_xinputSlots[i];
            }
        }
        for (const auto& pair : m_gameInputDevices) {
            if (pair.second->GetDevicePath() == m_selectedDeviceId) {
                return pair.second;
            }
        }
        for (const auto& pair : m_steamInputDevices) {
            if (pair.second->GetDevicePath() == m_selectedDeviceId) {
                return pair.second;
            }
        }
    }

    if (!m_hidDevices.empty()) {
        // 优先选择带有效映射配置的手柄
        for (const auto& pair : m_hidDevices) {
            if (pair.second->HasProfile()) {
                return pair.second;
            }
        }
        return m_hidDevices.begin()->second;
    }

    for (int i = 0; i < 4; i++) {
        if (m_xinputSlots[i] && !IsXInputSlotBlockedLocked(i)) return m_xinputSlots[i];
    }

    for (const auto& pair : m_gameInputDevices) {
        if (pair.second->IsConnected()) {
            return pair.second;
        }
    }

    for (const auto& pair : m_steamInputDevices) {
        if (pair.second->IsConnected()) {
            return pair.second;
        }
    }

    return nullptr;
}

bool GamepadManager::IsDevicePresent(const IGamepad* device) const {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    for (const auto& pair : m_hidDevices) {
        if (pair.second.get() == device) return true;
    }
    for (int i = 0; i < 4; ++i) {
        if (m_xinputSlots[i].get() == device && !IsXInputSlotBlockedLocked(i)) return true;
    }
    for (const auto& pair : m_gameInputDevices) {
        if (pair.second.get() == device) return true;
    }
    for (const auto& pair : m_steamInputDevices) {
        if (pair.second.get() == device) return true;
    }
    return false;
}

std::vector<std::shared_ptr<IGamepad>> GamepadManager::GetAllDevices() const {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    std::vector<std::shared_ptr<IGamepad>> devices;

    // 添加所有 HID 设备（包含了已配对的和纯 HID 的）
    for (const auto& pair : m_hidDevices) {
        devices.push_back(pair.second);
    }

    // XInput - 仅添加那些“未与任何 HID 设备配对且未被屏蔽”的独立槽位。
    // 这能防止用户在 UI 上看到一个 Xbox 手柄出现重复的两个条目。
    for (int i = 0; i < 4; i++) {
        if (m_xinputSlots[i] && m_xinputSlots[i]->IsConnected() &&
            !IsXInputSlotBlockedLocked(i) &&
            (!m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed) || !m_pairedSlots[i])) {
            devices.push_back(m_xinputSlots[i]);
        }
    }

    for (const auto& pair : m_gameInputDevices) {
        devices.push_back(pair.second);
    }

    // Steam Input 在拆分模式下全部列出；统一模式下仅包含未能匹配到本地原生设备的句柄
    for (const auto& pair : m_steamInputDevices) {
        if (pair.second->IsConnected()) {
            devices.push_back(pair.second);
        }
    }

    return devices;
}

void GamepadManager::ReloadDeviceFilterRules() {
    const auto filterRules = SettingsManager::Get().GetDeviceFilterRules();
    std::vector<std::shared_ptr<GamepadHID>> removedHidDevices;
    std::vector<HANDLE> unblockedHidHandles;
    HWND notifyHwnd = nullptr;
    bool listChanged = false;

    {
        std::lock_guard<std::mutex> lock(m_deviceMutex);
        notifyHwnd = m_notifyHwnd;
        const bool unifiedEffective = m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed);

        // 1. 活跃 HID 命中新规则 -> 同步迁移到 m_blockedHidDevices，避免快照瞬间丢失或等待周期对账
        for (auto it = m_hidDevices.begin(); it != m_hidDevices.end();) {
            DeviceTreeInfo treeInfo;
            auto treeIt = m_activeHidTreeInfos.find(it->first);
            if (treeIt != m_activeHidTreeInfos.end()) {
                treeInfo = treeIt->second;
            } else {
                treeInfo.devicePath = it->second->GetDevicePath();
                treeInfo.vendorId = it->second->GetVendorId();
                treeInfo.productId = it->second->GetProductId();
                treeInfo.containerId = it->second->GetContainerId();
                treeInfo.containerIdStr = DeviceFilter::FormatCompactGuid(treeInfo.containerId);
            }

            const DeviceFilterRule* matchedRule = DeviceFilter::FindMatchingRule(treeInfo, filterRules);
            if (matchedRule != nullptr) {
                const bool propagate = DeviceFilter::ShouldPropagateRuleToContainer(*matchedRule);
                const int xidx = it->second->GetXInputIndex();
                if (xidx >= 0 && xidx < 4) {
                    m_pairedSlots[xidx] = false;
                    // 统一模式下，若已配对的 HID 被整机/驱动级规则屏蔽，同步抑制对应 XInput 槽位防止“复活”
                    if (unifiedEffective && propagate) {
                        m_linkedBlockedXInputSlots[xidx] = matchedRule->id;
                    }
                }
                if (m_selectedDeviceId == it->second->GetDevicePath()) {
                    m_selectedDeviceId.clear();
                }

                BlockedDeviceRecord record;
                record.protocol = "HID";
                record.displayName = it->second->GetName();
                record.matchedRuleId = matchedRule->id;
                record.blockReason = "direct";
                record.propagateToContainer = propagate;
                record.treeInfo = std::move(treeInfo);

                const uint64_t generation = m_hidDiscoveryGenerations[it->first];
                m_blockedHidDeviceGenerations[it->first] = generation;
                m_blockedHidDevices[it->first] = std::move(record);

                removedHidDevices.push_back(std::move(it->second));
                if (treeIt != m_activeHidTreeInfos.end()) {
                    m_activeHidTreeInfos.erase(treeIt);
                }
                it = m_hidDevices.erase(it);
                m_needsRepair = true;
                listChanged = true;
            } else {
                ++it;
            }
        }

        // 2. 逐条重评已屏蔽 HID：保留仍命中的记录，仅对不再命中任何规则的句柄触发精准重扫
        for (auto it = m_blockedHidDevices.begin(); it != m_blockedHidDevices.end();) {
            const DeviceFilterRule* matchedRule = DeviceFilter::FindMatchingRule(it->second.treeInfo, filterRules);
            if (matchedRule != nullptr) {
                it->second.matchedRuleId = matchedRule->id;
                it->second.blockReason = "direct";
                it->second.propagateToContainer = DeviceFilter::ShouldPropagateRuleToContainer(*matchedRule);
                ++it;
            } else {
                m_blockedHidDeviceGenerations.erase(it->first);
                unblockedHidHandles.push_back(static_cast<HANDLE>(it->first));
                it = m_blockedHidDevices.erase(it);
                listChanged = true;
            }
        }

        // 3. 同步重评 GameInput 活跃与屏蔽表（跨协议容器联动即刻生效）
        const auto blockedContainers = CollectBlockedContainersLocked();
        for (auto it = m_gameInputDevices.begin(); it != m_gameInputDevices.end();) {
            auto treeIt = m_activeGameInputTreeInfos.find(it->first);
            const DeviceTreeInfo* treePtr = treeIt != m_activeGameInputTreeInfos.end() ? &treeIt->second : nullptr;
            std::string matchedRuleId;
            bool crossLinked = false;
            bool propagate = false;
            if (DeviceFilter::MatchesCrossProtocolBlock(
                    it->second->GetContainerId(),
                    it->second->GetVendorId(),
                    it->second->GetProductId(),
                    treePtr,
                    filterRules,
                    blockedContainers,
                    &matchedRuleId,
                    &crossLinked,
                    &propagate)) {
                if (m_selectedDeviceId == it->second->GetDevicePath()) {
                    m_selectedDeviceId.clear();
                }
                BlockedDeviceRecord rec;
                rec.protocol = "GameInput";
                rec.displayName = it->second->GetName();
                rec.matchedRuleId = matchedRuleId;
                rec.blockReason = crossLinked ? "container_linked" : "direct";
                rec.propagateToContainer = propagate;
                if (treePtr) {
                    rec.treeInfo = *treePtr;
                } else {
                    rec.treeInfo.vendorId = it->second->GetVendorId();
                    rec.treeInfo.productId = it->second->GetProductId();
                    rec.treeInfo.containerId = it->second->GetContainerId();
                    rec.treeInfo.containerIdStr = DeviceFilter::FormatCompactGuid(rec.treeInfo.containerId);
                }
                m_blockedGameInputDevices[it->first] = std::move(rec);
                if (treeIt != m_activeGameInputTreeInfos.end()) {
                    m_activeGameInputTreeInfos.erase(treeIt);
                }
                it = m_gameInputDevices.erase(it);
                listChanged = true;
            } else {
                ++it;
            }
        }
        for (auto it = m_blockedGameInputDevices.begin(); it != m_blockedGameInputDevices.end();) {
            std::string matchedRuleId;
            bool crossLinked = false;
            bool propagate = false;
            if (DeviceFilter::MatchesCrossProtocolBlock(
                    it->second.treeInfo.containerId,
                    it->second.treeInfo.vendorId,
                    it->second.treeInfo.productId,
                    &it->second.treeInfo,
                    filterRules,
                    blockedContainers,
                    &matchedRuleId,
                    &crossLinked,
                    &propagate)) {
                it->second.matchedRuleId = matchedRuleId;
                it->second.blockReason = crossLinked ? "container_linked" : "direct";
                it->second.propagateToContainer = propagate;
                ++it;
            } else {
                it = m_blockedGameInputDevices.erase(it);
                listChanged = true;
            }
        }

        // 4. 同步重评 XInput 槽位屏蔽态
        SyncXInputBlockedStateLocked(filterRules, listChanged);

        // 5. 同步重评 SteamInput 活跃与屏蔽表
        const auto updatedBlockedContainers = CollectBlockedContainersLocked();
        for (auto it = m_steamInputDevices.begin(); it != m_steamInputDevices.end();) {
            DeviceTreeInfo steamTree = BuildSteamInputTreeInfo(
                it->first, it->second->GetTypeId(), it->second->GetTypeName());
            std::string matchedRuleId;
            bool crossLinked = false;
            bool propagate = false;
            bool blocked = DeviceFilter::MatchesCrossProtocolBlock(
                GUID_NULL, 0, 0, &steamTree, filterRules, updatedBlockedContainers,
                &matchedRuleId, &crossLinked, &propagate);
            std::string blockReason = crossLinked ? "container_linked" : "direct";
            const int gpIdx = it->second->GetGamepadIndex();
            if (!blocked && gpIdx >= 0 && gpIdx < 4) {
                auto bxIt = m_blockedXInputDevices.find(gpIdx);
                if (bxIt != m_blockedXInputDevices.end()) {
                    blocked = true;
                    matchedRuleId = bxIt->second.matchedRuleId;
                    blockReason = "xinput_linked";
                }
            }
            if (blocked) {
                if (m_selectedDeviceId == it->second->GetDevicePath()) {
                    m_selectedDeviceId.clear();
                }
                BlockedDeviceRecord rec;
                rec.protocol = "SteamInput";
                rec.displayName = it->second->GetName();
                rec.matchedRuleId = matchedRuleId;
                rec.blockReason = blockReason;
                rec.propagateToContainer = false;
                rec.treeInfo = std::move(steamTree);
                m_blockedSteamInputDevices[it->first] = std::move(rec);
                it = m_steamInputDevices.erase(it);
                listChanged = true;
            } else {
                ++it;
            }
        }
        for (auto it = m_blockedSteamInputDevices.begin(); it != m_blockedSteamInputDevices.end();) {
            std::string matchedRuleId;
            bool crossLinked = false;
            bool propagate = false;
            if (DeviceFilter::MatchesCrossProtocolBlock(
                    GUID_NULL, 0, 0, &it->second.treeInfo, filterRules, updatedBlockedContainers,
                    &matchedRuleId, &crossLinked, &propagate)) {
                it->second.matchedRuleId = matchedRuleId;
                it->second.blockReason = crossLinked ? "container_linked" : "direct";
                ++it;
            } else if (it->second.blockReason == "xinput_linked" &&
                       HasEnabledRuleId(filterRules, it->second.matchedRuleId)) {
                ++it;
            } else {
                it = m_blockedSteamInputDevices.erase(it);
                listChanged = true;
            }
        }
    }

    // 锁外停止并释放被移除的 HID 设备
    for (auto& dev : removedHidDevices) {
        dev->StopDirectPoll();
        dev.reset();
    }

    // 仅对刚解除屏蔽的 HID 句柄排队重发现，不影响其他仍处于屏蔽状态的设备
    for (HANDLE handle : unblockedHidHandles) {
        QueueDeviceDiscovery(handle);
    }

    if (listChanged && notifyHwnd) {
        PostMessage(notifyHwnd, WM_APP + 2, 0, 0);
    }
}

size_t GamepadManager::GetBlockedDeviceCount() const {
    std::lock_guard<std::mutex> lock(m_deviceMutex);
    return m_blockedHidDevices.size() +
           m_blockedGameInputDevices.size() +
           m_blockedSteamInputDevices.size() +
           m_blockedXInputDevices.size();
}

GamepadManager::DeviceFilterStateSnapshot GamepadManager::GetDeviceFilterStateSnapshot() const {
    DeviceFilterStateSnapshot snapshot;
    snapshot.rules = SettingsManager::Get().GetDeviceFilterRules();

    std::lock_guard<std::mutex> lock(m_deviceMutex);
    for (const auto& pair : m_hidDevices) {
        ActiveDeviceFilterInfo info;
        info.id = pair.second->GetDevicePath();
        info.name = pair.second->GetName();
        info.protocol = "HID";
        auto treeIt = m_activeHidTreeInfos.find(pair.first);
        if (treeIt != m_activeHidTreeInfos.end()) {
            info.treeInfo = treeIt->second;
        } else {
            info.treeInfo.vendorId = pair.second->GetVendorId();
            info.treeInfo.productId = pair.second->GetProductId();
            info.treeInfo.containerId = pair.second->GetContainerId();
            info.treeInfo.containerIdStr = DeviceFilter::FormatCompactGuid(info.treeInfo.containerId);
        }
        snapshot.activeDevices.push_back(std::move(info));
    }

    for (int i = 0; i < 4; ++i) {
        if (m_xinputSlots[i] && m_xinputSlots[i]->IsConnected() &&
            !IsXInputSlotBlockedLocked(i) &&
            (!m_crossProtocolAssistsEnabled.load(std::memory_order_relaxed) || !m_pairedSlots[i])) {
            ActiveDeviceFilterInfo info;
            info.id = m_xinputSlots[i]->GetDevicePath();
            info.name = m_xinputSlots[i]->GetName();
            info.protocol = "XInput";
            info.treeInfo = BuildXInputTreeInfo(i);
            snapshot.activeDevices.push_back(std::move(info));
        }
    }

    for (const auto& pair : m_gameInputDevices) {
        ActiveDeviceFilterInfo info;
        info.id = pair.second->GetDevicePath();
        info.name = pair.second->GetName();
        info.protocol = "GameInput";
        auto treeIt = m_activeGameInputTreeInfos.find(pair.first);
        if (treeIt != m_activeGameInputTreeInfos.end()) {
            info.treeInfo = treeIt->second;
        } else {
            info.treeInfo.vendorId = pair.second->GetVendorId();
            info.treeInfo.productId = pair.second->GetProductId();
            info.treeInfo.containerId = pair.second->GetContainerId();
            info.treeInfo.containerIdStr = DeviceFilter::FormatCompactGuid(info.treeInfo.containerId);
        }
        snapshot.activeDevices.push_back(std::move(info));
    }

    for (const auto& pair : m_steamInputDevices) {
        if (!pair.second->IsConnected()) continue;
        ActiveDeviceFilterInfo info;
        info.id = pair.second->GetDevicePath();
        info.name = pair.second->GetName();
        info.protocol = "SteamInput";
        info.treeInfo = BuildSteamInputTreeInfo(
            pair.first, pair.second->GetTypeId(), pair.second->GetTypeName());
        snapshot.activeDevices.push_back(std::move(info));
    }

    for (const auto& pair : m_blockedHidDevices) {
        snapshot.blockedDevices.push_back(pair.second);
    }
    for (const auto& pair : m_blockedXInputDevices) {
        snapshot.blockedDevices.push_back(pair.second);
    }
    for (const auto& pair : m_blockedGameInputDevices) {
        snapshot.blockedDevices.push_back(pair.second);
    }
    for (const auto& pair : m_blockedSteamInputDevices) {
        snapshot.blockedDevices.push_back(pair.second);
    }

    return snapshot;
}
