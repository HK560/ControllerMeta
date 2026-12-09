#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace DeviceDump {

struct UsbPollingEstimate {
    double intervalMs = 0.0;
    double nominalHz = 0.0;
};

struct NotableDriverMatch {
    std::string driver;
    std::string category;
    std::string note;
};

struct FlatTreeNodeInput {
    std::string instanceId;
    std::string parentInstanceId;
};

struct TreeNodeLink {
    size_t inputIndex = 0;
    std::vector<size_t> childLinkIndices;
    bool isRoot = false;
};

// HID Usage Page / Usage 解码
std::string DecodeHidUsagePage(uint16_t usagePage);
std::string DecodeHidUsage(uint16_t usagePage, uint16_t usage);
std::string DecodeLinkCollectionType(uint8_t collectionType);

// Windows PnP DevNode 状态位与问题码解码
std::vector<std::string> DecodeDevNodeStatusFlags(uint32_t status);
std::string DecodeCmProblemCode(uint32_t problemCode);

// USB 速率、传输类型、bInterval 回报率换算与 BCD 版本格式化
std::string DecodeUsbSpeed(uint8_t speed);
std::string DecodeUsbTransferType(uint8_t bmAttributes);
UsbPollingEstimate ComputeUsbPollingInterval(uint8_t usbSpeed, uint8_t transferType, uint8_t bInterval);
std::string FormatBcdVersion(uint16_t bcd);

// XInput / DirectInput / GameInput 能力与标志位解码
std::string DecodeXInputSubType(uint8_t subType);
std::vector<std::string> DecodeXInputCapsFlags(uint16_t flags);
std::string DecodeXInputBatteryType(uint8_t batteryType);
std::string DecodeXInputBatteryLevel(uint8_t batteryLevel);

std::string DecodeDirectInputDevType(uint32_t dwDevType);
std::vector<std::string> DecodeDirectInputCapsFlags(uint32_t dwFlags);

std::vector<std::string> DecodeGameInputKinds(uint32_t kinds);
std::vector<std::string> DecodeGameInputRumbleMotors(uint32_t motors);

// 传输总线推断、特殊/虚拟/过滤驱动识别与设备树层级构建
std::string InferTransportType(
    const std::vector<std::string>& enumerators,
    const std::vector<std::string>& services,
    const std::vector<std::string>& hardwareIds,
    const std::string& devicePath);

std::vector<NotableDriverMatch> DetectNotableDrivers(const std::vector<std::string>& servicesAndFilters);

std::vector<TreeNodeLink> BuildNodeHierarchy(const std::vector<FlatTreeNodeInput>& nodes);

// ContainerId 有效性校验（排除 Windows 基础计算机默认 ContainerId）与宿主总线/Hub 节点判定
bool IsBaseComputerContainerId(const std::string& containerId);
bool IsUsableDeviceContainerId(const std::string& containerId);
bool IsSystemBusOrHubDevNode(
    const std::string& instanceId,
    const std::string& enumerator,
    const std::string& service,
    const std::string& className,
    const std::vector<std::string>& hardwareIds,
    const std::vector<std::string>& compatibleIds);

} // namespace DeviceDump
