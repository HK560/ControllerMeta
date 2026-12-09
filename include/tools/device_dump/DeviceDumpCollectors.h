#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "tools/device_dump/DeviceDumpModels.h"

namespace DeviceDump {

std::unordered_map<std::string, RawInputHidEntry> EnumerateRawInputHidMap();

std::vector<HidInterfaceDump> EnumerateAllPresentHidBasics(
    const std::unordered_map<std::string, RawInputHidEntry>& rawInputMap);

void PopulateDeepHidMetadata(HidInterfaceDump& entry);

std::vector<XInputSlotDump> EnumerateXInputSlots(XInputRuntimeSummary& summary);

std::vector<DirectInputDeviceDump> EnumerateDirectInputDevices(bool& outAvailable);

// 从设备接口路径（或已是 PnP 实例 ID）解析规范 PnP Instance ID 与物理外设根节点 ID
std::string ResolveInstanceIdFromDevicePath(const std::string& devicePath, bool includePhantomNodes = false);
std::string ResolvePhysicalDeviceRootInstanceId(const std::string& instanceId, bool includePhantomNodes = false);

// 单次扫描全机 PnP 列表，仅索引目标 ContainerId 集合下的 DevNode
std::unordered_map<std::string, std::vector<DEVINST>> IndexSystemPnpNodesByContainer(
    const std::unordered_set<std::string>& targetContainers,
    bool includePhantomNodes);

std::vector<DevNodeDump> CollectContainerPnpTree(
    const std::vector<DEVINST>& containerDevInsts,
    const std::vector<std::string>& seedInstanceIds,
    bool expandSubtreeFromDeviceRoot,
    bool includePhantomNodes);

UsbInfoDump ProbeUsbHardwareInfo(const std::vector<DevNodeDump>& pnpNodes, const std::string& transport);

// 直接基于已采集的 PnP 节点构建协议能力，避免重复全机遍历
void BuildProtocolCapabilitiesFromNodes(
    PhysicalDeviceDump& dev,
    const HidInterfaceDump* primaryHid);

void BuildDeviceDiagnosticHints(PhysicalDeviceDump& dev);

} // namespace DeviceDump
