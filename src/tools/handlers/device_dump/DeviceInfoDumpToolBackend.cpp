#define NOMINMAX
#include <Windows.h>
#include <objbase.h>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "DataSource.h"
#include "DeviceFilter.h"
#include "GameInputHelper.h"
#include "GamepadManager.h"
#include "IGamepad.h"
#include "ISteamService.h"
#include "tools/IToolBackend.h"
#include "tools/device_dump/DeviceDumpCollectors.h"
#include "tools/device_dump/DeviceDumpDecoder.h"
#include "tools/device_dump/DeviceDumpModels.h"
#include "tools/device_dump/DeviceDumpSerializer.h"

#include "rapidjson/document.h"

extern GamepadManager g_gamepadManager;

using namespace rapidjson;
using namespace DeviceDump;

namespace {

struct ScopedComInit {
    HRESULT hr = E_FAIL;
    explicit ScopedComInit(DWORD coinit = COINIT_MULTITHREADED) {
        hr = CoInitializeEx(nullptr, coinit);
    }
    ~ScopedComInit() {
        if (SUCCEEDED(hr)) {
            CoUninitialize();
        }
    }
};

std::vector<ControllerMetaRuntimeDump> CollectControllerMetaRuntime(
    const std::vector<std::shared_ptr<IGamepad>>& allManaged,
    const std::vector<GamepadManager::BlockedDeviceRecord>& blockedDevices,
    std::unordered_set<std::string>& outKnownPaths) {
    std::vector<ControllerMetaRuntimeDump> cmDevices;
    cmDevices.reserve(allManaged.size());

    for (const auto& dev : allManaged) {
        if (!dev) continue;
        ControllerMetaRuntimeDump cm;
        cm.id = dev->GetDevicePath();
        cm.name = dev->GetName();
        cm.driverName = dev->GetDriverName();
        cm.layoutType = dev->GetLayoutType();
        cm.protocol = dev->GetProtocolString();
        cm.dataSource = DataSourceToString(dev->GetDataSource());
        cm.vendorId = dev->GetVendorId();
        cm.productId = dev->GetProductId();
        cm.containerId = dev->GetContainerId();
        cm.containerIdStr = DeviceFilter::FormatCompactGuid(cm.containerId);
        cm.isConnected = dev->IsConnected();
        cm.hasProfile = dev->HasProfile();
        cm.hasProtocolHandler = dev->HasProtocolHandler();
        cm.hasIMU = dev->HasIMU();
        cm.hasNativeRumble = dev->HasNativeRumble();
        cm.hasAdaptiveTriggers = dev->HasAdaptiveTriggers();
        cm.supportsXInput = dev->SupportsXInput();
        cm.xinputIndex = dev->GetXInputIndex();
        cm.resolvedXInputIndex = dev->GetResolvedXInputIndex();
        cm.steamInputHandle = dev->GetSteamInputHandle();

        if (!cm.id.empty()) {
            outKnownPaths.insert(NormalizeDevicePathKey(cm.id));
        }

        if (dev->GetProtocol() == GamepadProtocol::HID) {
            const std::string dbgJson = dev->GetDebugReportJSON();
            Document dbg;
            if (!dbg.Parse(dbgJson.c_str()).HasParseError() && dbg.IsObject()) {
                if (dbg.HasMember("matchedProfile") && dbg["matchedProfile"].IsString()) {
                    cm.matchedProfile = dbg["matchedProfile"].GetString();
                }
                if (dbg.HasMember("matchByAxisIndex") && dbg["matchByAxisIndex"].IsBool()) {
                    cm.matchMode = dbg["matchByAxisIndex"].GetBool() ? "Index" : "Usage";
                }
                if (dbg.HasMember("runtimeSnapshot") && dbg["runtimeSnapshot"].IsObject()) {
                    const auto& rt = dbg["runtimeSnapshot"];
                    if (rt.HasMember("reportRateHz") && rt["reportRateHz"].IsNumber()) {
                        cm.reportRateHz = rt["reportRateHz"].GetDouble();
                    }
                    if (rt.HasMember("jitterMs") && rt["jitterMs"].IsNumber()) {
                        cm.jitterMs = rt["jitterMs"].GetDouble();
                    }
                    if (rt.HasMember("latencyMs") && rt["latencyMs"].IsNumber()) {
                        cm.latencyMs = rt["latencyMs"].GetDouble();
                    }
                    if (rt.HasMember("directPollActive") && rt["directPollActive"].IsBool()) {
                        cm.directPollActive = rt["directPollActive"].GetBool();
                    }
                    if (rt.HasMember("hidWriteHandleOpen") && rt["hidWriteHandleOpen"].IsBool()) {
                        cm.hidWriteHandleOpen = rt["hidWriteHandleOpen"].GetBool();
                    }
                }
                if (dbg.HasMember("xinputDiag") && dbg["xinputDiag"].IsObject()) {
                    const auto& xi = dbg["xinputDiag"];
                    if (xi.HasMember("pairingMethod") && xi["pairingMethod"].IsString()) {
                        cm.pairingMethod = xi["pairingMethod"].GetString();
                    }
                    if (xi.HasMember("triggerSource") && xi["triggerSource"].IsString()) {
                        cm.triggerSource = xi["triggerSource"].GetString();
                    }
                    if (xi.HasMember("hasXInputTriggers") && xi["hasXInputTriggers"].IsBool()) {
                        cm.hasXInputTriggers = xi["hasXInputTriggers"].GetBool();
                    }
                }
            }
        }

        cmDevices.push_back(std::move(cm));
    }

    for (const auto& blk : blockedDevices) {
        if (!blk.treeInfo.devicePath.empty()) {
            outKnownPaths.insert(NormalizeDevicePathKey(blk.treeInfo.devicePath));
        }
    }

    return cmDevices;
}

std::vector<GameInputDeviceDump> CollectGameInputSnapshotDumps() {
    const auto giSnapshots = GameInputHelper::Instance().GetDeviceSnapshots();
    std::vector<GameInputDeviceDump> result;
    result.reserve(giSnapshots.size());
    for (const auto& snap : giSnapshots) {
        GameInputDeviceDump gi;
        gi.id = snap.id;
        gi.displayName = snap.displayName;
        gi.pnpPath = snap.pnpPath;
        gi.containerId = snap.containerId;
        gi.containerIdStr = DeviceFilter::FormatCompactGuid(snap.containerId);
        if (gi.containerIdStr.empty() && !snap.pnpPath.empty()) {
            const auto tree = DeviceFilter::QueryDeviceTreeInfoByPnpPath(
                snap.pnpPath, snap.vendorId, snap.productId);
            gi.containerId = tree.containerId;
            gi.containerIdStr = tree.containerIdStr;
        }
        gi.vendorId = snap.vendorId;
        gi.productId = snap.productId;
        gi.revisionNumber = snap.revisionNumber;
        gi.supportedInputMask = static_cast<uint32_t>(snap.supportedInput);
        gi.supportedInputNames = DecodeGameInputKinds(gi.supportedInputMask);
        gi.supportedRumbleMask = static_cast<uint32_t>(snap.supportedRumbleMotors);
        gi.supportedRumbleNames = DecodeGameInputRumbleMotors(gi.supportedRumbleMask);
        gi.hasMotion = (gi.supportedInputMask & 0x00000100u) != 0 ||
                       GameInputHelper::Instance().HasMotion(gi.containerId);
        result.push_back(std::move(gi));
    }
    return result;
}

std::string CollectFullDumpJson(bool includePhantomNodes, bool includeAllHidSiblings) {
    const auto startTp = std::chrono::steady_clock::now();

    // ─── 1. ControllerMeta 运行时快照 ─────────────────────────────
    const auto allManaged = g_gamepadManager.GetAllDevices();
    const auto filterSnapshot = g_gamepadManager.GetDeviceFilterStateSnapshot();

    FullDumpBuildInput out;
    out.includePhantomNodes = includePhantomNodes;
    out.includeAllHidSiblings = includeAllHidSiblings;
    out.unifiedEnabled = g_gamepadManager.IsUnifiedDeviceRecognitionEnabled();
    out.unifiedDegraded = g_gamepadManager.IsUnifiedDeviceRecognitionDegraded();
    out.directHidMode = g_gamepadManager.IsDirectHIDMode();
    out.crossProtocolAssists = g_gamepadManager.AreCrossProtocolAssistsEnabled();
    out.filterRuleCount = filterSnapshot.rules.size();
    out.blockedDevices = filterSnapshot.blockedDevices;

    std::unordered_set<std::string> knownPathsLower;
    auto cmDevices = CollectControllerMetaRuntime(allManaged, out.blockedDevices, knownPathsLower);
    out.activeManagedCount = cmDevices.size();

    // ─── 2. 各输入 API 与 HID 接口基础枚举 ─────────────────────────
    const auto rawInputMap = EnumerateRawInputHidMap();
    auto allHidBasics = EnumerateAllPresentHidBasics(rawInputMap);

    out.xinputSlots = EnumerateXInputSlots(out.xinputSummary);
    out.directInputDevices = EnumerateDirectInputDevices(out.directInputAvailable);
    out.gameInputDevices = CollectGameInputSnapshotDumps();
    out.gameInputRuntimeUnsupported = GameInputHelper::Instance().IsRuntimeUnsupported();

    out.isSteamBuild = SteamService().IsSteamBuild();
    out.isSteamAvailable = SteamService().IsAvailable();
    if (out.isSteamAvailable) {
        for (const auto& sc : SteamService().GetControllers()) {
            SteamInputDeviceDump si;
            si.handle = sc.handle;
            si.typeName = sc.typeName;
            si.typeId = sc.typeId;
            si.gamepadIndex = sc.gamepadIndex;
            si.hasMotion = sc.hasMotion;
            out.steamInputDevices.push_back(std::move(si));
        }
    }

    // ─── 3. 种子 ContainerId / 物理设备根筛选目标 HID 接口 ──────────
    std::unordered_map<std::string, std::string> instanceIdByPathLower;
    instanceIdByPathLower.reserve(allHidBasics.size());
    for (const auto& h : allHidBasics) {
        if (!h.path.empty() && !h.instanceId.empty()) {
            instanceIdByPathLower.emplace(NormalizeDevicePathKey(h.path), h.instanceId);
        }
    }

    std::unordered_map<std::string, std::string> resolvedInstanceByPathLower;
    auto resolveInstanceId = [&](const std::string& devicePath, const std::string& knownInstanceId) -> std::string {
        if (!knownInstanceId.empty()) {
            return knownInstanceId;
        }
        if (devicePath.empty()) {
            return {};
        }
        const std::string pathKey = NormalizeDevicePathKey(devicePath);
        if (const auto it = instanceIdByPathLower.find(pathKey); it != instanceIdByPathLower.end()) {
            return it->second;
        }
        if (const auto it = resolvedInstanceByPathLower.find(pathKey); it != resolvedInstanceByPathLower.end()) {
            return it->second;
        }
        std::string resolved = ResolveInstanceIdFromDevicePath(devicePath, includePhantomNodes);
        resolvedInstanceByPathLower.emplace(pathKey, resolved);
        return resolved;
    };

    std::unordered_map<std::string, std::string> physicalRootByInstUpper;
    auto resolvePhysicalRootUpper = [&](const std::string& instanceId) -> std::string {
        if (instanceId.empty()) {
            return {};
        }
        const std::string instUpper = ToUpperAscii(instanceId);
        if (const auto it = physicalRootByInstUpper.find(instUpper); it != physicalRootByInstUpper.end()) {
            return it->second;
        }
        std::string rootUpper = ToUpperAscii(ResolvePhysicalDeviceRootInstanceId(instanceId, includePhantomNodes));
        physicalRootByInstUpper.emplace(instUpper, rootUpper);
        return rootUpper;
    };

    std::unordered_set<std::string> seedContainers;
    std::unordered_set<std::string> seedPhysicalRoots;
    auto addSeed = [&](const std::string& cid, const std::string& devicePath, const std::string& knownInstanceId) {
        if (IsUsableDeviceContainerId(cid)) {
            seedContainers.insert(cid);
            return;
        }
        const std::string instId = resolveInstanceId(devicePath, knownInstanceId);
        const std::string rootUpper = resolvePhysicalRootUpper(instId);
        if (!rootUpper.empty()) {
            seedPhysicalRoots.insert(rootUpper);
        }
    };

    for (const auto& h : allHidBasics) {
        if (h.isGamepadClass) {
            addSeed(h.containerIdStr, h.path, h.instanceId);
        }
    }
    for (const auto& cm : cmDevices) {
        addSeed(cm.containerIdStr, cm.id, "");
    }
    for (const auto& blk : out.blockedDevices) {
        addSeed(blk.treeInfo.containerIdStr, blk.treeInfo.devicePath, blk.treeInfo.instanceId);
    }
    for (const auto& gi : out.gameInputDevices) {
        addSeed(gi.containerIdStr, gi.pnpPath, "");
    }
    for (const auto& di : out.directInputDevices) {
        addSeed(di.containerIdStr, di.hidPath, "");
    }

    for (auto& h : allHidBasics) {
        const bool matchesManagedPath = knownPathsLower.count(NormalizeDevicePathKey(h.path)) > 0;
        const bool hasUsableCid = IsUsableDeviceContainerId(h.containerIdStr);
        const bool inSeedContainer = hasUsableCid && seedContainers.count(h.containerIdStr) > 0;
        bool inSeedRoot = false;
        if (includeAllHidSiblings && !seedPhysicalRoots.empty() && !h.isGamepadClass && !inSeedContainer && !hasUsableCid) {
            const std::string rootUpper = resolvePhysicalRootUpper(resolveInstanceId(h.path, h.instanceId));
            inSeedRoot = !rootUpper.empty() && seedPhysicalRoots.count(rootUpper) > 0;
        }
        if (h.isGamepadClass || matchesManagedPath || (includeAllHidSiblings && (inSeedContainer || inSeedRoot))) {
            PopulateDeepHidMetadata(h);
            out.keptHidInterfaces.push_back(std::move(h));
        }
    }

    // ─── 4. 聚合为物理设备并关联跨协议槽位 ────────────────────────
    std::unordered_map<std::string, size_t> deviceIdxByKey;
    auto ensurePhysicalDevice = [&](const std::string& key, const std::string& containerIdStr) -> PhysicalDeviceDump& {
        const auto it = deviceIdxByKey.find(key);
        if (it != deviceIdxByKey.end()) {
            auto& existing = out.physicalDevices[it->second];
            if (existing.containerId.empty() && !containerIdStr.empty()) {
                existing.containerId = containerIdStr;
            }
            return existing;
        }
        PhysicalDeviceDump dev;
        dev.key = key;
        dev.containerId = containerIdStr;
        const size_t idx = out.physicalDevices.size();
        deviceIdxByKey.emplace(key, idx);
        out.physicalDevices.push_back(std::move(dev));
        return out.physicalDevices[idx];
    };

    auto resolveDeviceGroupKey = [&](
        const std::string& containerIdStr,
        const std::string& devicePath,
        const std::string& instanceId,
        const std::string& standaloneFallback) -> std::string {
        if (IsUsableDeviceContainerId(containerIdStr)) {
            return containerIdStr;
        }
        const std::string instId = resolveInstanceId(devicePath, instanceId);
        const std::string rootUpper = resolvePhysicalRootUpper(instId);
        if (!rootUpper.empty()) {
            return "devroot:" + rootUpper;
        }
        return standaloneFallback;
    };

    for (const auto& h : out.keptHidInterfaces) {
        const std::string key = resolveDeviceGroupKey(
            h.containerIdStr, h.path, h.instanceId,
            "standalone:hid:" + NormalizeDevicePathKey(h.path));
        auto& dev = ensurePhysicalDevice(key, h.containerIdStr);
        if (dev.containerIdGuid.empty() && h.containerId != GUID_NULL) {
            dev.containerIdGuid = FormatGuidHyphenated(h.containerId);
        }
        dev.hidInterfaces.push_back(h);
    }

    for (const auto& cm : cmDevices) {
        const std::string key = resolveDeviceGroupKey(
            cm.containerIdStr, cm.id, "",
            "standalone:cm:" + cm.protocol + ":" + NormalizeDevicePathKey(cm.id));
        auto& dev = ensurePhysicalDevice(key, cm.containerIdStr);
        if (dev.containerIdGuid.empty() && cm.containerId != GUID_NULL) {
            dev.containerIdGuid = FormatGuidHyphenated(cm.containerId);
        }
        dev.cmDevices.push_back(cm);
    }

    for (const auto& di : out.directInputDevices) {
        const std::string key = resolveDeviceGroupKey(
            di.containerIdStr, di.hidPath, "",
            "standalone:dinput:" + di.instanceGuid);
        auto& dev = ensurePhysicalDevice(key, di.containerIdStr);
        if (dev.containerIdGuid.empty() && di.containerId != GUID_NULL) {
            dev.containerIdGuid = FormatGuidHyphenated(di.containerId);
        }
        dev.directInputDevices.push_back(di);
    }

    for (const auto& gi : out.gameInputDevices) {
        const std::string key = resolveDeviceGroupKey(
            gi.containerIdStr, gi.pnpPath, "",
            "standalone:gameinput:" + gi.id);
        auto& dev = ensurePhysicalDevice(key, gi.containerIdStr);
        if (dev.containerIdGuid.empty() && gi.containerId != GUID_NULL) {
            dev.containerIdGuid = FormatGuidHyphenated(gi.containerId);
        }
        dev.gameInputDevices.push_back(gi);
    }

    for (const auto& blk : out.blockedDevices) {
        const std::string key = resolveDeviceGroupKey(
            blk.treeInfo.containerIdStr, blk.treeInfo.devicePath, blk.treeInfo.instanceId, "");
        if (key.empty()) continue;
        auto& dev = ensurePhysicalDevice(key, blk.treeInfo.containerIdStr);
        if (dev.containerIdGuid.empty() && blk.treeInfo.containerId != GUID_NULL) {
            dev.containerIdGuid = FormatGuidHyphenated(blk.treeInfo.containerId);
        }
        dev.blockedRecords.push_back(blk);
    }

    std::unordered_set<int> pairedXInputIndices;
    std::unordered_set<uint64_t> pairedSteamHandles;
    for (auto& dev : out.physicalDevices) {
        std::set<int> matchedSlots;
        std::set<uint64_t> matchedHandles;

        for (const auto& cm : dev.cmDevices) {
            if (cm.resolvedXInputIndex >= 0 && cm.resolvedXInputIndex < 4) matchedSlots.insert(cm.resolvedXInputIndex);
            if (cm.steamInputHandle != 0) matchedHandles.insert(cm.steamInputHandle);
        }
        for (const auto& si : out.steamInputDevices) {
            if (matchedHandles.count(si.handle) > 0 || (si.gamepadIndex >= 0 && matchedSlots.count(si.gamepadIndex) > 0)) {
                dev.steamInputDevices.push_back(si);
                pairedSteamHandles.insert(si.handle);
                if (si.gamepadIndex >= 0 && si.gamepadIndex < 4) matchedSlots.insert(si.gamepadIndex);
            }
        }
        for (const auto& xi : out.xinputSlots) {
            if (matchedSlots.count(xi.userIndex) > 0) {
                dev.xinputSlots.push_back(xi);
                pairedXInputIndices.insert(xi.userIndex);
            }
        }
    }

    for (const auto& xi : out.xinputSlots) {
        if (pairedXInputIndices.count(xi.userIndex) == 0) out.unpairedXInput.push_back(xi);
    }
    for (const auto& si : out.steamInputDevices) {
        if (pairedSteamHandles.count(si.handle) == 0) out.unpairedSteamInput.push_back(si);
    }

    // ─── 5. 单次遍历索引全机 PnP 容器节点并完善各设备拓扑与 USB 探测 ──
    std::unordered_set<std::string> physicalContainerIds;
    for (const auto& dev : out.physicalDevices) {
        if (IsUsableDeviceContainerId(dev.containerId)) {
            physicalContainerIds.insert(dev.containerId);
        }
    }
    const auto pnpIndex = IndexSystemPnpNodesByContainer(physicalContainerIds, includePhantomNodes);

    for (auto& dev : out.physicalDevices) {
        std::vector<std::string> seedInstanceIds;
        std::unordered_set<std::string> seenSeedsUpper;
        auto appendSeedInst = [&](const std::string& instId) {
            if (instId.empty()) return;
            const std::string upper = ToUpperAscii(instId);
            if (seenSeedsUpper.insert(upper).second) {
                seedInstanceIds.push_back(instId);
            }
        };

        for (const auto& h : dev.hidInterfaces) {
            appendSeedInst(resolveInstanceId(h.path, h.instanceId));
        }
        for (const auto& cm : dev.cmDevices) {
            appendSeedInst(resolveInstanceId(cm.id, ""));
        }
        for (const auto& di : dev.directInputDevices) {
            appendSeedInst(resolveInstanceId(di.hidPath, ""));
        }
        for (const auto& gi : dev.gameInputDevices) {
            appendSeedInst(resolveInstanceId(gi.pnpPath, ""));
        }
        for (const auto& blk : dev.blockedRecords) {
            appendSeedInst(resolveInstanceId(blk.treeInfo.devicePath, blk.treeInfo.instanceId));
        }

        const bool useUniqueContainer = IsUsableDeviceContainerId(dev.containerId);
        const auto pnpIt = useUniqueContainer ? pnpIndex.find(dev.containerId) : pnpIndex.end();
        const std::vector<DEVINST> emptyInsts;
        dev.pnpNodes = CollectContainerPnpTree(
            pnpIt != pnpIndex.end() ? pnpIt->second : emptyInsts,
            seedInstanceIds,
            !useUniqueContainer,
            includePhantomNodes);

        const HidInterfaceDump* primaryHid = nullptr;
        for (const auto& h : dev.hidInterfaces) {
            if (h.isGamepadClass) {
                primaryHid = &h;
                break;
            }
        }
        if (!primaryHid && !dev.hidInterfaces.empty()) {
            primaryHid = &dev.hidInterfaces.front();
        }

        if (primaryHid) {
            dev.vendorId = primaryHid->vendorId;
            dev.productId = primaryHid->productId;
            dev.versionNumber = primaryHid->versionNumber;
            dev.manufacturer = primaryHid->manufacturerString;
            dev.serialNumber = primaryHid->serialNumberString;
            if (!primaryHid->productString.empty()) dev.displayName = primaryHid->productString;
        }
        for (const auto& cm : dev.cmDevices) {
            if (dev.vendorId == 0 && cm.vendorId != 0) dev.vendorId = cm.vendorId;
            if (dev.productId == 0 && cm.productId != 0) dev.productId = cm.productId;
            if (dev.displayName.empty() && !cm.name.empty()) dev.displayName = cm.name;
        }
        for (const auto& gi : dev.gameInputDevices) {
            if (dev.vendorId == 0 && gi.vendorId != 0) dev.vendorId = gi.vendorId;
            if (dev.productId == 0 && gi.productId != 0) dev.productId = gi.productId;
            if (dev.versionNumber == 0 && gi.revisionNumber != 0) dev.versionNumber = gi.revisionNumber;
            if (dev.displayName.empty() && !gi.displayName.empty()) dev.displayName = gi.displayName;
        }
        for (const auto& di : dev.directInputDevices) {
            if (dev.vendorId == 0 && di.vendorId != 0) dev.vendorId = di.vendorId;
            if (dev.productId == 0 && di.productId != 0) dev.productId = di.productId;
            if (dev.displayName.empty() && !di.productName.empty()) dev.displayName = di.productName;
        }
        for (const auto& n : dev.pnpNodes) {
            if (!n.inContainer) continue;
            if (dev.displayName.empty() && !n.friendlyName.empty()) dev.displayName = n.friendlyName;
            if (dev.displayName.empty() && !n.busReportedDeviceDesc.empty()) dev.displayName = n.busReportedDeviceDesc;
            if (dev.manufacturer.empty() && !n.manufacturer.empty()) dev.manufacturer = n.manufacturer;
        }
        if (dev.displayName.empty()) {
            dev.displayName = "Unknown Controller (" + FormatHex(dev.vendorId, 4) + ":" + FormatHex(dev.productId, 4) + ")";
        }

        std::vector<std::string> enumerators;
        std::vector<std::string> servicesAndFilters;
        std::vector<std::string> hwIds;
        for (const auto& n : dev.pnpNodes) {
            if (!n.inContainer) continue;
            if (!n.enumerator.empty()) enumerators.push_back(n.enumerator);
            if (!n.service.empty()) servicesAndFilters.push_back(n.service);
            for (const auto& f : n.upperFilters) servicesAndFilters.push_back(f);
            for (const auto& f : n.lowerFilters) servicesAndFilters.push_back(f);
            for (const auto& id : n.hardwareIds) hwIds.push_back(id);
        }
        dev.transport = InferTransportType(enumerators, servicesAndFilters, hwIds, primaryHid ? primaryHid->path : "");
        dev.notableDrivers = DetectNotableDrivers(servicesAndFilters);

        BuildProtocolCapabilitiesFromNodes(dev, primaryHid);
        dev.usbInfo = ProbeUsbHardwareInfo(dev.pnpNodes, dev.transport);
        BuildDeviceDiagnosticHints(dev);
    }

    const auto endTp = std::chrono::steady_clock::now();
    out.scanDurationMs = std::chrono::duration<double, std::milli>(endTp - startTp).count();

    return SerializeFullDumpDocument(out);
}

} // namespace

class DeviceInfoDumpToolBackend final : public IToolBackend {
public:
    ~DeviceInfoDumpToolBackend() override {
        std::optional<PendingRequest> dropped;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stopping = true;
            dropped = std::move(m_pending);
            m_pending.reset();
        }
        if (dropped && dropped->ctx.reply) {
            dropped->ctx.reply(false, "{}", "shutdown");
        }
        m_cv.notify_all();
        if (m_worker.joinable()) {
            m_worker.join();
        }
    }

    const char* GetToolId() const override { return "device-info-dump"; }

    void HandleRequest(const ToolRequestContext& ctx, const Value& payload) override {
        if (ctx.action != "dump_devices") {
            ctx.reply(false, "{}", "unsupported_action");
            return;
        }

        PendingRequest req;
        req.ctx = ctx;
        if (payload.IsObject()) {
            if (payload.HasMember("includePhantomNodes") && payload["includePhantomNodes"].IsBool()) {
                req.includePhantomNodes = payload["includePhantomNodes"].GetBool();
            }
            if (payload.HasMember("includeAllHidSiblings") && payload["includeAllHidSiblings"].IsBool()) {
                req.includeAllHidSiblings = payload["includeAllHidSiblings"].GetBool();
            }
        }

        std::optional<PendingRequest> superseded;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_stopping) {
                ctx.reply(false, "{}", "shutdown");
                return;
            }
            if (!m_worker.joinable()) {
                m_worker = std::thread(&DeviceInfoDumpToolBackend::WorkerLoop, this);
            }
            if (m_pending.has_value()) {
                superseded = std::move(m_pending);
            }
            m_pending = std::move(req);
        }
        if (superseded && superseded->ctx.reply) {
            superseded->ctx.reply(false, "{}", "superseded");
        }
        m_cv.notify_one();
    }

private:
    struct PendingRequest {
        ToolRequestContext ctx;
        bool includePhantomNodes = false;
        bool includeAllHidSiblings = true;
    };

    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_stopping = false;
    std::optional<PendingRequest> m_pending;
    std::thread m_worker;

    void WorkerLoop() {
        ScopedComInit comGuard(COINIT_MULTITHREADED);
        for (;;) {
            PendingRequest req;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cv.wait(lock, [this]() { return m_stopping || m_pending.has_value(); });
                if (m_stopping && !m_pending.has_value()) {
                    return;
                }
                if (m_stopping) {
                    return;
                }
                req = std::move(*m_pending);
                m_pending.reset();
            }

            std::string json = CollectFullDumpJson(req.includePhantomNodes, req.includeAllHidSiblings);
            if (req.ctx.reply) {
                req.ctx.reply(true, json, "");
            }
        }
    }
};

std::unique_ptr<IToolBackend> CreateDeviceInfoDumpToolBackend() {
    return std::make_unique<DeviceInfoDumpToolBackend>();
}
