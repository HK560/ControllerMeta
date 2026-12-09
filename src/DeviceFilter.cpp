#include "DeviceFilter.h"
#include "Utils.h"
#include <cfgmgr32.h>
#include <devpkey.h>
#include <hidsdi.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cctype>

#pragma comment(lib, "cfgmgr32.lib")
#pragma comment(lib, "hid.lib")

namespace {

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int sizeNeeded = WideCharToMultiByte(
        CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0) return {};
    std::string out(static_cast<size_t>(sizeNeeded), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), &out[0], sizeNeeded, nullptr, nullptr);
    return out;
}

bool EqualsIgnoreCase(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return false;
    return _stricmp(a.c_str(), b.c_str()) == 0;
}

bool IsNullGuidLocal(const GUID& guid) {
    return guid == GUID_NULL;
}

bool ReadDevNodeStringProperty(DEVINST inst, const DEVPROPKEY& key, std::string& out) {
    DEVPROPTYPE propType = 0;
    WCHAR buf[512] = {};
    ULONG len = sizeof(buf);
    if (CM_Get_DevNode_PropertyW(inst, &key, &propType, reinterpret_cast<PBYTE>(buf), &len, 0) == CR_SUCCESS &&
        buf[0] != L'\0') {
        out = WideToUtf8(buf);
        return !out.empty();
    }
    return false;
}

void PopulateNodeAndAncestors(DEVINST devInst, DeviceTreeInfo& info) {
    if (devInst == 0) return;

    ReadDevNodeStringProperty(devInst, DEVPKEY_Device_FriendlyName, info.friendlyName);
    ReadDevNodeStringProperty(devInst, DEVPKEY_Device_DeviceDesc, info.description);
    ReadDevNodeStringProperty(devInst, DEVPKEY_Device_Service, info.service);
    ReadDevNodeStringProperty(devInst, DEVPKEY_Device_HardwareIds, info.hardwareId);

    if (IsNullGuidLocal(info.containerId)) {
        DEVPROPTYPE propType = 0;
        GUID cid = GUID_NULL;
        ULONG cidSize = sizeof(GUID);
        if (CM_Get_DevNode_PropertyW(
                devInst, &DEVPKEY_Device_ContainerId, &propType,
                reinterpret_cast<PBYTE>(&cid), &cidSize, 0) == CR_SUCCESS &&
            !IsNullGuidLocal(cid)) {
            info.containerId = cid;
            info.containerIdStr = DeviceFilter::FormatCompactGuid(cid);
        }
    }

    // 向上遍历最多 10 层父节点，捕获复合设备父节点 (usbccgp) 及虚拟总线驱动服务名
    DEVINST currentInst = devInst;
    for (int level = 0; level < 10; ++level) {
        DEVINST parentInst = 0;
        if (CM_Get_Parent(&parentInst, currentInst, 0) != CR_SUCCESS || parentInst == 0) {
            break;
        }

        DeviceTreeNodeInfo node;
        WCHAR parentIdBuf[MAX_DEVICE_ID_LEN] = {};
        if (CM_Get_Device_IDW(parentInst, parentIdBuf, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS &&
            parentIdBuf[0] != L'\0') {
            node.instanceId = WideToUtf8(parentIdBuf);
        }
        ReadDevNodeStringProperty(parentInst, DEVPKEY_Device_Service, node.service);
        if (!ReadDevNodeStringProperty(parentInst, DEVPKEY_Device_FriendlyName, node.description)) {
            ReadDevNodeStringProperty(parentInst, DEVPKEY_Device_DeviceDesc, node.description);
        }

        if (!node.instanceId.empty() || !node.service.empty() || !node.description.empty()) {
            info.ancestors.push_back(std::move(node));
        }

        // 停止在根设备节点
        if (node.instanceId.rfind("HTREE\\ROOT\\", 0) == 0) {
            break;
        }
        currentInst = parentInst;
    }
}

} // namespace

namespace DeviceFilter {

std::string FormatCompactGuid(const GUID& guid) {
    if (IsNullGuidLocal(guid)) return {};
    char buf[40] = {};
    snprintf(buf, sizeof(buf),
             "%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x",
             guid.Data1, guid.Data2, guid.Data3,
             guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3],
             guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7]);
    return std::string(buf);
}

DeviceTreeInfo QueryDeviceTreeInfoByInterfacePath(
    const std::wstring& devicePath,
    uint16_t vendorId,
    uint16_t productId,
    uint16_t usagePage,
    uint16_t usage) {
    DeviceTreeInfo info;
    info.devicePath = WideToUtf8(devicePath);
    info.vendorId = vendorId;
    info.productId = productId;
    info.usagePage = usagePage;
    info.usage = usage;

    if (devicePath.empty()) return info;

    DEVPROPTYPE propType = 0;
    ULONG propSize = sizeof(GUID);
    if (CM_Get_Device_Interface_PropertyW(
            devicePath.c_str(), &DEVPKEY_Device_ContainerId, &propType,
            reinterpret_cast<PBYTE>(&info.containerId), &propSize, 0) == CR_SUCCESS) {
        info.containerIdStr = FormatCompactGuid(info.containerId);
    }

    WCHAR instanceIdBuf[512] = {};
    ULONG instanceSize = sizeof(instanceIdBuf);
    if (CM_Get_Device_Interface_PropertyW(
            devicePath.c_str(), &DEVPKEY_Device_InstanceId, &propType,
            reinterpret_cast<PBYTE>(instanceIdBuf), &instanceSize, 0) == CR_SUCCESS &&
        instanceIdBuf[0] != L'\0') {
        info.instanceId = WideToUtf8(instanceIdBuf);
        DEVINST devInst = 0;
        if (CM_Locate_DevNodeW(&devInst, instanceIdBuf, CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) {
            PopulateNodeAndAncestors(devInst, info);
        }
    }

    // 兜底从 USB/HID 产品字符串读取名称，避免部分复合接口 FriendlyName 为空
    if (info.friendlyName.empty()) {
        HANDLE hHid = CreateFileW(
            devicePath.c_str(), 0,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr);
        if (hHid != INVALID_HANDLE_VALUE) {
            WCHAR productW[256] = {};
            if (HidD_GetProductString(hHid, productW, sizeof(productW)) && productW[0] != L'\0') {
                info.friendlyName = WideToUtf8(productW);
            }
            CloseHandle(hHid);
        }
    }

    return info;
}

DeviceTreeInfo QueryDeviceTreeInfoByPnpPath(
    const std::string& pnpPath,
    uint16_t vendorId,
    uint16_t productId) {
    if (pnpPath.empty()) {
        DeviceTreeInfo info;
        info.vendorId = vendorId;
        info.productId = productId;
        return info;
    }

    const std::wstring widePath = Utf8ToWide(pnpPath);
    // 设备接口路径以 \\?\ 或 \??\ 开头，可直接按接口路径查询
    if (widePath.rfind(L"\\\\?\\", 0) == 0 || widePath.rfind(L"\\??\\", 0) == 0) {
        return QueryDeviceTreeInfoByInterfacePath(widePath, vendorId, productId, 0, 0);
    }

    // 否则尝试作为 Device Instance ID 直接定位节点
    DeviceTreeInfo info;
    info.devicePath = pnpPath;
    info.instanceId = pnpPath;
    info.vendorId = vendorId;
    info.productId = productId;

    DEVINST devInst = 0;
    if (CM_Locate_DevNodeW(&devInst, const_cast<DEVINSTID_W>(widePath.c_str()), CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) {
        PopulateNodeAndAncestors(devInst, info);
    }
    return info;
}

bool IsRuleValid(const DeviceFilterRule& rule) {
    if (rule.id.empty() || rule.mode.empty()) return false;
    if (rule.mode == "vid_pid") return rule.vendorId != 0;
    if (rule.mode == "instance") return !rule.instanceId.empty();
    if (rule.mode == "container") return !rule.containerId.empty();
    if (rule.mode == "service") return !rule.service.empty();
    if (rule.mode == "ancestor") return !rule.ancestorInstanceId.empty();
    return false;
}

bool ShouldPropagateRuleToContainer(const DeviceFilterRule& rule) {
    if (rule.mode == "instance") return false;
    if (rule.mode == "vid_pid" && rule.matchUsage) return false;
    return true;
}

bool IsSystemGenericService(const std::string& service) {
    if (service.empty()) return false;
    static const std::unordered_set<std::string> kSystemServices = {
        "hidusb", "hidbth", "hidclass", "mshidkmdf", "hidparse", "hid_device",
        "usbccgp", "usbhub", "usbhub3", "usbxhci", "usbehci", "usbuhci", "usbohci",
        "bthusb", "bthport", "bthleenum", "rfcomm",
        "pci", "acpi", "acpi_hal", "compositebus", "umbus", "swenum", "root",
        "mouhid", "kbdhid",
        "xusb22", "xusb21", "xboxgip", "xboxgipsrv", "xinputhid", "winusb"
    };
    std::string lower = service;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return kSystemServices.find(lower) != kSystemServices.end();
}

bool MatchesRule(const DeviceTreeInfo& info, const DeviceFilterRule& rule) {
    if (!rule.enabled) return false;

    if (rule.mode == "vid_pid") {
        if (rule.vendorId == 0 || info.vendorId != rule.vendorId || info.productId != rule.productId) {
            return false;
        }
        if (rule.matchUsage) {
            return info.usagePage == rule.usagePage && info.usage == rule.usage;
        }
        return true;
    }

    if (rule.mode == "instance") {
        if (EqualsIgnoreCase(info.instanceId, rule.instanceId)) return true;
        return EqualsIgnoreCase(info.devicePath, rule.instanceId);
    }

    if (rule.mode == "container") {
        return !info.containerIdStr.empty() && EqualsIgnoreCase(info.containerIdStr, rule.containerId);
    }

    if (rule.mode == "service") {
        if (EqualsIgnoreCase(info.service, rule.service)) return true;
        for (const auto& ancestor : info.ancestors) {
            if (EqualsIgnoreCase(ancestor.service, rule.service)) {
                return true;
            }
        }
        return false;
    }

    if (rule.mode == "ancestor") {
        if (EqualsIgnoreCase(info.instanceId, rule.ancestorInstanceId)) return true;
        for (const auto& ancestor : info.ancestors) {
            if (EqualsIgnoreCase(ancestor.instanceId, rule.ancestorInstanceId)) {
                return true;
            }
        }
        return false;
    }

    return false;
}

const DeviceFilterRule* FindMatchingRule(
    const DeviceTreeInfo& info,
    const std::vector<DeviceFilterRule>& rules) {
    for (const auto& rule : rules) {
        if (MatchesRule(info, rule)) {
            return &rule;
        }
    }
    return nullptr;
}

std::string FindMatchingRuleId(
    const DeviceTreeInfo& info,
    const std::vector<DeviceFilterRule>& rules) {
    const DeviceFilterRule* matched = FindMatchingRule(info, rules);
    return matched ? matched->id : std::string{};
}

bool MatchesCrossProtocolBlock(
    const GUID& containerId,
    uint16_t vendorId,
    uint16_t productId,
    const DeviceTreeInfo* optionalTreeInfo,
    const std::vector<DeviceFilterRule>& rules,
    const std::unordered_map<std::string, std::string>& blockedContainers,
    std::string* outRuleId,
    bool* outCrossProtocolLinked,
    bool* outPropagateToContainer) {
    if (outCrossProtocolLinked) *outCrossProtocolLinked = false;
    if (outPropagateToContainer) *outPropagateToContainer = false;

    // 1. 优先检查完整设备树直接命中规则（保留精确的直接命中归因）
    if (optionalTreeInfo) {
        if (const DeviceFilterRule* matched = FindMatchingRule(*optionalTreeInfo, rules)) {
            if (outRuleId) *outRuleId = matched->id;
            if (outCrossProtocolLinked) *outCrossProtocolLinked = false;
            if (outPropagateToContainer) *outPropagateToContainer = ShouldPropagateRuleToContainer(*matched);
            return true;
        }
    }

    const std::string cidStr = FormatCompactGuid(containerId);

    // 2. 兜底按 VID/PID 或 Container 规则直接匹配（适用于缺乏设备树的协议）
    DeviceTreeInfo minimal;
    minimal.containerId = containerId;
    minimal.containerIdStr = cidStr;
    minimal.vendorId = vendorId;
    minimal.productId = productId;
    for (const auto& rule : rules) {
        if (!rule.enabled) continue;
        if (rule.mode == "vid_pid" && !rule.matchUsage && MatchesRule(minimal, rule)) {
            if (outRuleId) *outRuleId = rule.id;
            if (outCrossProtocolLinked) *outCrossProtocolLinked = false;
            if (outPropagateToContainer) *outPropagateToContainer = true;
            return true;
        }
        if (rule.mode == "container" && MatchesRule(minimal, rule)) {
            if (outRuleId) *outRuleId = rule.id;
            if (outCrossProtocolLinked) *outCrossProtocolLinked = false;
            if (outPropagateToContainer) *outPropagateToContainer = true;
            return true;
        }
    }

    // 3. 跨协议容器联动：同物理设备已在其他协议因整机/驱动级规则被屏蔽，记录真实源规则 ID
    if (!cidStr.empty()) {
        auto linkedIt = blockedContainers.find(cidStr);
        if (linkedIt != blockedContainers.end()) {
            if (outRuleId) *outRuleId = linkedIt->second;
            if (outCrossProtocolLinked) *outCrossProtocolLinked = true;
            if (outPropagateToContainer) *outPropagateToContainer = true;
            return true;
        }
    }
    return false;
}

void SerializeRuleToJson(
    const DeviceFilterRule& rule,
    rapidjson::Value& outObj,
    rapidjson::Document::AllocatorType& allocator) {
    outObj.SetObject();
    outObj.AddMember("id", rapidjson::Value(rule.id.c_str(), allocator), allocator);
    outObj.AddMember("mode", rapidjson::Value(rule.mode.c_str(), allocator), allocator);
    outObj.AddMember("label", rapidjson::Value(rule.label.c_str(), allocator), allocator);
    outObj.AddMember("vendorId", rule.vendorId, allocator);
    outObj.AddMember("productId", rule.productId, allocator);
    outObj.AddMember("matchUsage", rule.matchUsage, allocator);
    outObj.AddMember("usagePage", rule.usagePage, allocator);
    outObj.AddMember("usage", rule.usage, allocator);
    outObj.AddMember("instanceId", rapidjson::Value(rule.instanceId.c_str(), allocator), allocator);
    outObj.AddMember("containerId", rapidjson::Value(rule.containerId.c_str(), allocator), allocator);
    outObj.AddMember("service", rapidjson::Value(rule.service.c_str(), allocator), allocator);
    outObj.AddMember("ancestorInstanceId", rapidjson::Value(rule.ancestorInstanceId.c_str(), allocator), allocator);
    outObj.AddMember("enabled", rule.enabled, allocator);
}

bool DeserializeRuleFromJson(
    const rapidjson::Value& obj,
    DeviceFilterRule& outRule) {
    if (!obj.IsObject()) return false;
    DeviceFilterRule rule;
    if (obj.HasMember("id") && obj["id"].IsString()) rule.id = obj["id"].GetString();
    if (obj.HasMember("mode") && obj["mode"].IsString()) rule.mode = obj["mode"].GetString();
    if (obj.HasMember("label") && obj["label"].IsString()) rule.label = obj["label"].GetString();
    if (obj.HasMember("vendorId") && obj["vendorId"].IsUint()) rule.vendorId = static_cast<uint16_t>(obj["vendorId"].GetUint());
    if (obj.HasMember("productId") && obj["productId"].IsUint()) rule.productId = static_cast<uint16_t>(obj["productId"].GetUint());
    if (obj.HasMember("matchUsage") && obj["matchUsage"].IsBool()) rule.matchUsage = obj["matchUsage"].GetBool();
    if (obj.HasMember("usagePage") && obj["usagePage"].IsUint()) rule.usagePage = static_cast<uint16_t>(obj["usagePage"].GetUint());
    if (obj.HasMember("usage") && obj["usage"].IsUint()) rule.usage = static_cast<uint16_t>(obj["usage"].GetUint());
    if (obj.HasMember("instanceId") && obj["instanceId"].IsString()) rule.instanceId = obj["instanceId"].GetString();
    if (obj.HasMember("containerId") && obj["containerId"].IsString()) rule.containerId = obj["containerId"].GetString();
    if (obj.HasMember("service") && obj["service"].IsString()) rule.service = obj["service"].GetString();
    if (obj.HasMember("ancestorInstanceId") && obj["ancestorInstanceId"].IsString()) rule.ancestorInstanceId = obj["ancestorInstanceId"].GetString();
    rule.enabled = !obj.HasMember("enabled") || !obj["enabled"].IsBool() || obj["enabled"].GetBool();
    if (!IsRuleValid(rule)) return false;
    outRule = std::move(rule);
    return true;
}

namespace {

std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool ContainsAsciiIgnoreCase(const std::string& haystack, const char* needle) {
    if (haystack.empty() || !needle || needle[0] == '\0') return false;
    return ToLowerAscii(haystack).find(ToLowerAscii(needle)) != std::string::npos;
}

void AddUniqueToken(std::vector<std::string>& list, const std::string& token) {
    if (token.empty()) return;
    if (std::find(list.begin(), list.end(), token) == list.end()) {
        list.push_back(token);
    }
}

bool AnyIdContains(const std::vector<std::string>& ids, const char* needle) {
    for (const auto& id : ids) {
        if (ContainsAsciiIgnoreCase(id, needle)) return true;
    }
    return false;
}

std::vector<std::string> ReadDevNodeMultiSzProp(DEVINST devInst, const DEVPROPKEY& key) {
    std::vector<std::string> result;
    DEVPROPTYPE pt = 0;
    WCHAR buf[2048] = {};
    ULONG len = sizeof(buf);
    if (CM_Get_DevNode_PropertyW(devInst, &key, &pt, reinterpret_cast<PBYTE>(buf), &len, 0) == CR_SUCCESS) {
        for (const WCHAR* q = buf; *q; q += wcslen(q) + 1) {
            std::string item = WideToUtf8(q);
            if (!item.empty()) result.push_back(std::move(item));
        }
    }
    return result;
}

} // namespace

void ClassifyDriverNodeProtocols(
    const std::string& service,
    const std::string& className,
    const std::vector<std::string>& hardwareIds,
    const std::vector<std::string>& compatibleIds,
    std::vector<std::string>& outProtocols,
    const std::vector<std::string>& filterDrivers) {
    const std::string svc = ToLowerAscii(service);
    const std::string cls = ToLowerAscii(className);
    std::vector<std::string> filtersLower;
    filtersLower.reserve(filterDrivers.size());
    for (const auto& f : filterDrivers) {
        if (!f.empty()) filtersLower.push_back(ToLowerAscii(f));
    }

    auto hasServiceOrFilter = [&](const char* target) -> bool {
        if (svc == target) return true;
        return std::find(filtersLower.begin(), filtersLower.end(), target) != filtersLower.end();
    };
    auto hasServiceOrFilterPrefix = [&](const char* prefix) -> bool {
        if (svc.rfind(prefix, 0) == 0) return true;
        for (const auto& f : filtersLower) {
            if (f.rfind(prefix, 0) == 0) return true;
        }
        return false;
    };

    // XUSB (Xbox 360 / 传统 XInput 驱动)
    if (hasServiceOrFilterPrefix("xusb") ||
        AnyIdContains(hardwareIds, "MS_COMP_XUSB") ||
        AnyIdContains(compatibleIds, "MS_COMP_XUSB")) {
        AddUniqueToken(outProtocols, "xusb");
    }

    // GIP (Xbox One / Series Gaming Input Protocol)
    if (hasServiceOrFilter("xboxgip") || hasServiceOrFilter("xboxgipsrv") || hasServiceOrFilter("dc1-controller") ||
        AnyIdContains(hardwareIds, "GIP\\") ||
        AnyIdContains(hardwareIds, "MS_COMP_GIP") ||
        AnyIdContains(compatibleIds, "MS_COMP_GIP") ||
        AnyIdContains(compatibleIds, "Class_FF&SubClass_47&Prot_D0")) {
        AddUniqueToken(outProtocols, "gip");
    }

    // XInput-over-HID (Xbox 蓝牙或 GIP / 第三方兼容 XInput-over-HID 过滤驱动)
    if (hasServiceOrFilter("xinputhid")) {
        AddUniqueToken(outProtocols, "xinputhid");
    }

    // 标准系统 HID 驱动栈
    if (svc == "hidusb" || svc == "hidbth" || svc == "mshidkmdf" ||
        svc == "bthleenum" || svc == "hid_device" || cls == "hidclass") {
        AddUniqueToken(outProtocols, "hid");
    }

    // WinUSB (常见于自定义协议、刷机/DFU 或特殊直通模式)
    if (hasServiceOrFilter("winusb")) {
        AddUniqueToken(outProtocols, "winusb");
    }
}

void ClassifyHidPrivateProtocol(
    uint16_t vendorId,
    uint16_t productId,
    uint16_t inputReportBytes,
    uint16_t outputReportBytes,
    uint16_t featureReportBytes,
    bool hasHid,
    std::string& outProtocol,
    std::string& outReason) {
    // 1. 优先按已知 VID/PID 精确匹配（与 IHidProtocolHandler::Create 保持一致）
    if (vendorId == 0x057E &&
        (productId == 0x2009 || productId == 0x2006 || productId == 0x2007 || productId == 0x200E)) {
        outProtocol = "switch";
        outReason = "vid_pid";
        return;
    }
    if (vendorId == 0x054C && (productId == 0x0CE6 || productId == 0x0DF2)) {
        outProtocol = "ds5";
        outReason = "vid_pid";
        return;
    }
    if (vendorId == 0x054C && (productId == 0x05C4 || productId == 0x09CC)) {
        outProtocol = "ds4";
        outReason = "vid_pid";
        return;
    }

    // 2. 次选按 Sony VID + HID 报告长度特征识别（兼容无线适配器或未收录 PID）
    if (vendorId == 0x054C && hasHid) {
        if ((inputReportBytes == 64 && outputReportBytes == 48) ||
            (inputReportBytes == 78 && outputReportBytes == 78)) {
            outProtocol = "ds5";
            outReason = "hid_caps";
            return;
        }
        if ((inputReportBytes == 64 && (outputReportBytes == 32 || featureReportBytes == 64)) ||
            (inputReportBytes == 78 && outputReportBytes >= 79)) {
            outProtocol = "ds4";
            outReason = "hid_caps";
            return;
        }
    }

    outProtocol = hasHid ? "generic" : "none";
    outReason = "none";
}

DeviceProtocolCapabilities DetectDeviceProtocolCapabilities(const DeviceProtocolProbeInput& input) {
    DeviceProtocolCapabilities caps;
    caps.activeProtocol = input.activeProtocol;
    caps.containerId = FormatCompactGuid(input.containerId);

    // 枚举同 ContainerId 下当前在线的设备管理器节点，识别实际挂载的驱动协议
    if (!IsNullGuidLocal(input.containerId)) {
        ULONG listSize = 0;
        if (CM_Get_Device_ID_List_SizeW(&listSize, nullptr, CM_GETIDLIST_FILTER_PRESENT) == CR_SUCCESS && listSize > 0) {
            std::vector<WCHAR> idList(listSize);
            if (CM_Get_Device_ID_ListW(nullptr, idList.data(), listSize, CM_GETIDLIST_FILTER_PRESENT) == CR_SUCCESS) {
                for (const WCHAR* p = idList.data(); *p; p += wcslen(p) + 1) {
                    DEVINST devInst = 0;
                    if (CM_Locate_DevNodeW(&devInst, const_cast<WCHAR*>(p), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) {
                        continue;
                    }
                    GUID nodeContainer = GUID_NULL;
                    DEVPROPTYPE pt = 0;
                    ULONG sz = sizeof(GUID);
                    if (CM_Get_DevNode_PropertyW(
                            devInst, &DEVPKEY_Device_ContainerId, &pt,
                            reinterpret_cast<PBYTE>(&nodeContainer), &sz, 0) != CR_SUCCESS ||
                        nodeContainer != input.containerId) {
                        continue;
                    }

                    std::string service;
                    std::string className;
                    std::string desc;
                    ReadDevNodeStringProperty(devInst, DEVPKEY_Device_Service, service);
                    ReadDevNodeStringProperty(devInst, DEVPKEY_Device_Class, className);
                    if (!ReadDevNodeStringProperty(devInst, DEVPKEY_Device_FriendlyName, desc)) {
                        ReadDevNodeStringProperty(devInst, DEVPKEY_Device_DeviceDesc, desc);
                    }
                    const auto hardwareIds = ReadDevNodeMultiSzProp(devInst, DEVPKEY_Device_HardwareIds);
                    const auto compatibleIds = ReadDevNodeMultiSzProp(devInst, DEVPKEY_Device_CompatibleIds);
                    // 兼容如 xinputhid 作为 UpperFilters/LowerFilters 挂载在 HidUsb 等主驱动之上的设备
                    auto filterDrivers = ReadDevNodeMultiSzProp(devInst, DEVPKEY_Device_UpperFilters);
                    const auto lowerFilters = ReadDevNodeMultiSzProp(devInst, DEVPKEY_Device_LowerFilters);
                    filterDrivers.insert(filterDrivers.end(), lowerFilters.begin(), lowerFilters.end());

                    ClassifyDriverNodeProtocols(service, className, hardwareIds, compatibleIds, caps.driverProtocols, filterDrivers);

                    if (!service.empty() || !className.empty()) {
                        caps.driverNodes.push_back(DetectedDriverNode{ service, className, desc });
                    }
                }
            }
        }
    } else if (!input.devicePath.empty()) {
        // 无 ContainerId 时回退到设备树祖先链
        const auto tree = QueryDeviceTreeInfoByInterfacePath(
            input.devicePath, input.vendorId, input.productId, input.usagePage, input.usage);
        std::vector<std::string> hwIds;
        if (!tree.hardwareId.empty()) hwIds.push_back(tree.hardwareId);
        ClassifyDriverNodeProtocols(tree.service, "", hwIds, {}, caps.driverProtocols);
        if (!tree.service.empty()) {
            caps.driverNodes.push_back(DetectedDriverNode{ tree.service, "", tree.friendlyName });
        }
        for (const auto& ancestor : tree.ancestors) {
            ClassifyDriverNodeProtocols(ancestor.service, "", {}, {}, caps.driverProtocols);
            if (!ancestor.service.empty()) {
                caps.driverNodes.push_back(DetectedDriverNode{ ancestor.service, "", ancestor.description });
            }
        }
    }

    const bool hasHidDriver = std::find(caps.driverProtocols.begin(), caps.driverProtocols.end(), "hid") != caps.driverProtocols.end();
    const bool hasHidPath = input.hasHid || hasHidDriver;

    ClassifyHidPrivateProtocol(
        input.vendorId,
        input.productId,
        input.inputReportBytes,
        input.outputReportBytes,
        input.featureReportBytes,
        hasHidPath,
        caps.hidProtocol,
        caps.hidProtocolReason);

    if (input.supportsXInput) AddUniqueToken(caps.apiSupport, "xinput");
    if (input.hasGameInput) AddUniqueToken(caps.apiSupport, "gameinput");
    if (hasHidPath) AddUniqueToken(caps.apiSupport, "rawinput_hid");
    if (input.hasDInput) AddUniqueToken(caps.apiSupport, "directinput");
    if (input.hasSteamInput) AddUniqueToken(caps.apiSupport, "steaminput");

    return caps;
}

rapidjson::Value SerializeDeviceProtocolCapabilities(
    const DeviceProtocolCapabilities& caps,
    rapidjson::Document::AllocatorType& allocator) {
    using namespace rapidjson;
    Value obj(kObjectType);
    obj.AddMember("containerId", Value(caps.containerId.c_str(), allocator), allocator);
    obj.AddMember("activeProtocol", Value(caps.activeProtocol.c_str(), allocator), allocator);
    obj.AddMember("hidProtocol", Value(caps.hidProtocol.c_str(), allocator), allocator);
    obj.AddMember("hidProtocolReason", Value(caps.hidProtocolReason.c_str(), allocator), allocator);

    Value drivers(kArrayType);
    for (const auto& proto : caps.driverProtocols) {
        drivers.PushBack(Value(proto.c_str(), allocator), allocator);
    }
    obj.AddMember("driverProtocols", drivers, allocator);

    Value apis(kArrayType);
    for (const auto& api : caps.apiSupport) {
        apis.PushBack(Value(api.c_str(), allocator), allocator);
    }
    obj.AddMember("apiSupport", apis, allocator);

    Value nodes(kArrayType);
    for (const auto& node : caps.driverNodes) {
        Value n(kObjectType);
        n.AddMember("service", Value(node.service.c_str(), allocator), allocator);
        n.AddMember("className", Value(node.className.c_str(), allocator), allocator);
        n.AddMember("description", Value(node.description.c_str(), allocator), allocator);
        nodes.PushBack(n, allocator);
    }
    obj.AddMember("driverNodes", nodes, allocator);
    return obj;
}

} // namespace DeviceFilter
