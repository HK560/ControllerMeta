#pragma once
#define NOMINMAX
#include <Windows.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "rapidjson/document.h"

// 设备树祖先节点信息（用于驱动服务名与设备树子树屏蔽）
struct DeviceTreeNodeInfo {
    std::string instanceId;
    std::string service;
    std::string description;
};

// 设备在 Windows PnP 设备树中的完整标识与属性快照
struct DeviceTreeInfo {
    std::string devicePath;
    std::string instanceId;
    std::string hardwareId;
    std::string service;
    std::string friendlyName;
    std::string description;
    GUID containerId = GUID_NULL;
    std::string containerIdStr;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    std::vector<DeviceTreeNodeInfo> ancestors;
};

// 用户配置的设备屏蔽过滤规则
struct DeviceFilterRule {
    std::string id;
    // 匹配模式: "vid_pid" | "instance" | "container" | "service" | "ancestor"
    std::string mode;
    // 供 UI 展示的可读名称（设备拔出后仍可识别规则来源）
    std::string label;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    bool matchUsage = false;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    std::string instanceId;
    std::string containerId;
    std::string service;
    std::string ancestorInstanceId;
    bool enabled = true;
};

namespace DeviceFilter {

// 将 GUID 格式化为紧凑十六进制字符串（全小写无连字符）
std::string FormatCompactGuid(const GUID& guid);

// 通过 HID 设备接口路径（\\?\HID#...）查询设备树属性与祖先节点链
DeviceTreeInfo QueryDeviceTreeInfoByInterfacePath(
    const std::wstring& devicePath,
    uint16_t vendorId = 0,
    uint16_t productId = 0,
    uint16_t usagePage = 0,
    uint16_t usage = 0);

// 通过通用 PnP 路径或 InstanceId 查询设备树属性（供 GameInput 等非 RawInput 协议使用）
DeviceTreeInfo QueryDeviceTreeInfoByPnpPath(
    const std::string& pnpPath,
    uint16_t vendorId = 0,
    uint16_t productId = 0);

// 校验单条规则的模式及关键匹配字段是否合法
bool IsRuleValid(const DeviceFilterRule& rule);

// 判断命中该规则后是否应向同物理设备（ContainerId）的其他协议扩散联动屏蔽
// 注：instance 与带 matchUsage 的 vid_pid 属于接口级精细屏蔽，不应连坐同物理设备的其他接口/协议
bool ShouldPropagateRuleToContainer(const DeviceFilterRule& rule);

// 判断指定 Windows 驱动服务是否属于系统通用基础服务（误屏蔽会导致整机同类手柄全部失联）
bool IsSystemGenericService(const std::string& service);

// 判断设备树信息是否命中单条规则
bool MatchesRule(const DeviceTreeInfo& info, const DeviceFilterRule& rule);

// 在规则列表中查找首个命中的规则指针；未命中返回 nullptr
const DeviceFilterRule* FindMatchingRule(
    const DeviceTreeInfo& info,
    const std::vector<DeviceFilterRule>& rules);

// 在规则列表中查找首个命中的规则 ID；未命中返回空字符串
std::string FindMatchingRuleId(
    const DeviceTreeInfo& info,
    const std::vector<DeviceFilterRule>& rules);

// 跨协议辅助：判断设备树、容器 ID 或 VID/PID 是否命中规则或已被屏蔽的容器映射（containerId -> sourceRuleId）
bool MatchesCrossProtocolBlock(
    const GUID& containerId,
    uint16_t vendorId,
    uint16_t productId,
    const DeviceTreeInfo* optionalTreeInfo,
    const std::vector<DeviceFilterRule>& rules,
    const std::unordered_map<std::string, std::string>& blockedContainers,
    std::string* outRuleId = nullptr,
    bool* outCrossProtocolLinked = nullptr,
    bool* outPropagateToContainer = nullptr);

// 序列化与反序列化单条过滤规则（供 SettingsManager 与 IpcRouter 共用，避免字段映射重复）
void SerializeRuleToJson(
    const DeviceFilterRule& rule,
    rapidjson::Value& outObj,
    rapidjson::Document::AllocatorType& allocator);

bool DeserializeRuleFromJson(
    const rapidjson::Value& obj,
    DeviceFilterRule& outRule);

struct DeviceProtocolProbeInput {
    GUID containerId = GUID_NULL;
    std::wstring devicePath;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    uint16_t inputReportBytes = 0;
    uint16_t outputReportBytes = 0;
    uint16_t featureReportBytes = 0;
    std::string activeProtocol;
    bool supportsXInput = false;
    bool hasGameInput = false;
    bool hasHid = false;
    bool hasDInput = false;
    bool hasSteamInput = false;
};

struct DetectedDriverNode {
    std::string service;
    std::string className;
    std::string description;
};

struct DeviceProtocolCapabilities {
    std::string containerId;
    std::vector<std::string> driverProtocols;
    std::string hidProtocol = "none";
    std::string hidProtocolReason = "none";
    std::vector<std::string> apiSupport;
    std::string activeProtocol;
    std::vector<DetectedDriverNode> driverNodes;
};

// 根据设备节点属性与 VID/PID/HID Caps 推导底层协议能力（纯函数，便于测试与跨模块复用）
void ClassifyDriverNodeProtocols(
    const std::string& service,
    const std::string& className,
    const std::vector<std::string>& hardwareIds,
    const std::vector<std::string>& compatibleIds,
    std::vector<std::string>& outProtocols,
    const std::vector<std::string>& filterDrivers = {});

void ClassifyHidPrivateProtocol(
    uint16_t vendorId,
    uint16_t productId,
    uint16_t inputReportBytes,
    uint16_t outputReportBytes,
    uint16_t featureReportBytes,
    bool hasHid,
    std::string& outProtocol,
    std::string& outReason);

// 采集指定物理设备（按 ContainerId 聚合）的底层驱动/总线与私有协议能力
DeviceProtocolCapabilities DetectDeviceProtocolCapabilities(const DeviceProtocolProbeInput& input);

rapidjson::Value SerializeDeviceProtocolCapabilities(
    const DeviceProtocolCapabilities& caps,
    rapidjson::Document::AllocatorType& allocator);

} // namespace DeviceFilter
