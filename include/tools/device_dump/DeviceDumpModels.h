#pragma once

#define NOMINMAX
#include <Windows.h>
#include <cfgmgr32.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "DeviceFilter.h"
#include "GamepadManager.h"
#include "tools/device_dump/DeviceDumpDecoder.h"

namespace DeviceDump {

struct RawInputHidEntry {
    std::string devicePath;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint16_t versionNumber = 0;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
};

struct HidValueCapDump {
    uint16_t usagePage = 0;
    std::string usagePageName;
    uint16_t usageMin = 0;
    uint16_t usageMax = 0;
    std::string usageName;
    bool isRange = false;
    uint8_t reportId = 0;
    uint16_t bitSize = 0;
    uint16_t reportCount = 0;
    int32_t logicalMin = 0;
    int32_t logicalMax = 0;
    int32_t physicalMin = 0;
    int32_t physicalMax = 0;
    uint32_t units = 0;
    bool isAbsolute = false;
    bool hasNull = false;
    uint16_t linkCollection = 0;
};

struct HidButtonCapDump {
    uint16_t usagePage = 0;
    std::string usagePageName;
    uint16_t usageMin = 0;
    uint16_t usageMax = 0;
    std::string usageName;
    uint16_t count = 0;
    bool isRange = false;
    uint8_t reportId = 0;
    uint16_t dataIndexMin = 0;
    uint16_t dataIndexMax = 0;
    uint16_t linkCollection = 0;
};

struct HidLinkCollectionDump {
    uint16_t index = 0;
    uint16_t usagePage = 0;
    std::string usagePageName;
    uint16_t usage = 0;
    std::string usageName;
    uint16_t parent = 0;
    uint16_t numberOfChildren = 0;
    uint16_t nextSibling = 0;
    uint16_t firstChild = 0;
    uint8_t collectionType = 0;
    std::string collectionTypeName;
    bool isAlias = false;
};

struct HidInterfaceDump {
    std::wstring pathW;
    std::string path;
    std::string instanceId;
    GUID containerId = GUID_NULL;
    std::string containerIdStr;
    bool inRawInput = false;
    bool isGamepadClass = false;
    bool queryOpenOk = false;
    uint32_t queryOpenErrorCode = 0;
    std::string queryOpenError;
    bool readAccessOk = false;
    uint32_t readAccessErrorCode = 0;
    std::string readAccessError;

    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint16_t versionNumber = 0;
    std::string manufacturerString;
    std::string productString;
    std::string serialNumberString;
    uint32_t inputBufferCount = 0;

    bool hasCaps = false;
    uint16_t usagePage = 0;
    std::string usagePageName;
    uint16_t usage = 0;
    std::string usageName;
    uint16_t inputReportByteLength = 0;
    uint16_t outputReportByteLength = 0;
    uint16_t featureReportByteLength = 0;
    uint16_t numberLinkCollectionNodes = 0;
    uint16_t numberInputButtonCaps = 0;
    uint16_t numberInputValueCaps = 0;
    uint16_t numberInputDataIndices = 0;
    uint16_t numberOutputButtonCaps = 0;
    uint16_t numberOutputValueCaps = 0;
    uint16_t numberOutputDataIndices = 0;
    uint16_t numberFeatureButtonCaps = 0;
    uint16_t numberFeatureValueCaps = 0;
    uint16_t numberFeatureDataIndices = 0;

    std::vector<uint8_t> inputReportIds;
    std::vector<uint8_t> outputReportIds;
    std::vector<uint8_t> featureReportIds;

    std::vector<HidLinkCollectionDump> linkCollections;
    std::vector<HidValueCapDump> inputValueCaps;
    std::vector<HidValueCapDump> outputValueCaps;
    std::vector<HidValueCapDump> featureValueCaps;
    std::vector<HidButtonCapDump> inputButtonCaps;
    std::vector<HidButtonCapDump> outputButtonCaps;
    std::vector<HidButtonCapDump> featureButtonCaps;
};

struct XInputRuntimeSummary {
    bool available = false;
    std::string loadedDll;
    std::string dllVersion;
    bool supportsGuideButton = false;
    bool supportsBatteryQuery = false;
};

struct XInputSlotDump {
    int userIndex = -1;
    uint32_t packetNumber = 0;
    uint8_t type = 0;
    uint8_t subType = 0;
    std::string subTypeName;
    uint16_t flags = 0;
    std::vector<std::string> flagNames;
    uint16_t supportedButtonsMask = 0;
    bool supportsVibration = false;
    uint16_t leftMotorResolution = 0;
    uint16_t rightMotorResolution = 0;
    bool batteryQueryAvailable = false;
    uint8_t batteryType = 0;
    std::string batteryTypeName;
    uint8_t batteryLevel = 0;
    std::string batteryLevelName;
};

struct DirectInputDeviceDump {
    std::string instanceGuid;
    std::string productGuid;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    std::string productName;
    std::string instanceName;
    uint32_t devType = 0;
    std::string devTypeName;
    uint32_t capsFlags = 0;
    std::vector<std::string> capsFlagNames;
    uint32_t axes = 0;
    uint32_t buttons = 0;
    uint32_t povs = 0;
    uint32_t ffSamplePeriod = 0;
    uint32_t ffMinTimeResolution = 0;
    uint32_t firmwareRevision = 0;
    uint32_t hardwareRevision = 0;
    uint32_t ffDriverVersion = 0;
    int joystickId = -1;
    std::string hidPath;
    bool isXInputIG = false;
    GUID containerId = GUID_NULL;
    std::string containerIdStr;
};

struct GameInputDeviceDump {
    std::string id;
    std::string displayName;
    std::string pnpPath;
    GUID containerId = GUID_NULL;
    std::string containerIdStr;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint16_t revisionNumber = 0;
    uint32_t supportedInputMask = 0;
    std::vector<std::string> supportedInputNames;
    uint32_t supportedRumbleMask = 0;
    std::vector<std::string> supportedRumbleNames;
    bool hasMotion = false;
};

struct SteamInputDeviceDump {
    uint64_t handle = 0;
    std::string typeName;
    int typeId = 0;
    int gamepadIndex = -1;
    bool hasMotion = false;
};

struct ControllerMetaRuntimeDump {
    std::string id;
    std::string name;
    std::string driverName;
    std::string layoutType;
    std::string protocol;
    std::string dataSource;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    GUID containerId = GUID_NULL;
    std::string containerIdStr;
    bool isConnected = false;
    bool hasProfile = false;
    bool hasProtocolHandler = false;
    bool hasIMU = false;
    bool hasNativeRumble = false;
    bool hasAdaptiveTriggers = false;
    bool supportsXInput = false;
    int xinputIndex = -1;
    int resolvedXInputIndex = -1;
    uint64_t steamInputHandle = 0;
    std::string matchedProfile;
    std::string matchMode;
    double reportRateHz = 0.0;
    double jitterMs = 0.0;
    double latencyMs = 0.0;
    bool directPollActive = false;
    bool hidWriteHandleOpen = false;
    std::string pairingMethod;
    std::string triggerSource;
    bool hasXInputTriggers = false;
};

struct DevNodeDump {
    DEVINST devInst = 0;
    std::string instanceId;
    std::string parentInstanceId;
    bool inContainer = false;
    bool isPresent = false;
    bool isStarted = false;
    uint32_t status = 0;
    std::vector<std::string> statusFlags;
    uint32_t problemCode = 0;
    std::string problemName;
    std::string friendlyName;
    std::string deviceDesc;
    std::string busReportedDeviceDesc;
    std::string manufacturer;
    std::string className;
    std::string classGuid;
    std::string enumerator;
    std::string service;
    std::vector<std::string> upperFilters;
    std::vector<std::string> lowerFilters;
    std::string driverKey;
    std::string driverVersion;
    std::string driverDate;
    std::string driverProvider;
    std::string driverInfPath;
    std::string driverInfSection;
    std::string locationInfo;
    std::vector<std::string> locationPaths;
    std::vector<std::string> hardwareIds;
    std::vector<std::string> compatibleIds;
    uint32_t deviceAddress = 0;
    bool hasDeviceAddress = false;
};

struct UsbEndpointDump {
    uint8_t endpointAddress = 0;
    std::string direction;
    uint8_t transferTypeRaw = 0;
    std::string transferType;
    uint16_t maxPacketSize = 0;
    uint8_t bInterval = 0;
    double pollingIntervalMs = 0.0;
    double nominalPollingRateHz = 0.0;
};

struct UsbInfoDump {
    bool available = false;
    std::string reason;
    std::string hubInstanceId;
    std::string usbDeviceInstanceId;
    uint32_t portNumber = 0;
    uint16_t deviceAddress = 0;
    uint8_t speedRaw = 0;
    std::string speedName;
    uint16_t bcdUsb = 0;
    std::string bcdUsbStr;
    uint16_t bcdDevice = 0;
    std::string bcdDeviceStr;
    uint8_t deviceClass = 0;
    uint8_t deviceSubClass = 0;
    uint8_t deviceProtocol = 0;
    uint8_t maxPacketSize0 = 0;
    uint8_t numConfigurations = 0;
    uint8_t currentConfigurationValue = 0;
    uint32_t connectionStatus = 0;
    std::string connectionStatusName;
    bool isHub = false;
    std::vector<UsbEndpointDump> endpoints;
};

struct DiagnosticHintDump {
    std::string severity; // "info" | "warn" | "error"
    std::string code;
    std::map<std::string, std::string> params;
};

struct PhysicalDeviceDump {
    std::string key;
    std::string containerId;
    std::string containerIdGuid;
    std::string displayName;
    std::string manufacturer;
    std::string serialNumber;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint16_t versionNumber = 0;
    std::string transport;

    DeviceFilter::DeviceProtocolCapabilities protocolCapabilities;
    std::vector<NotableDriverMatch> notableDrivers;
    UsbInfoDump usbInfo;
    std::vector<DevNodeDump> pnpNodes;
    std::vector<HidInterfaceDump> hidInterfaces;
    std::vector<ControllerMetaRuntimeDump> cmDevices;
    std::vector<XInputSlotDump> xinputSlots;
    std::vector<DirectInputDeviceDump> directInputDevices;
    std::vector<GameInputDeviceDump> gameInputDevices;
    std::vector<SteamInputDeviceDump> steamInputDevices;
    std::vector<GamepadManager::BlockedDeviceRecord> blockedRecords;
    std::vector<DiagnosticHintDump> diagnostics;
};

// 公共格式化与字符串规整工具（跨 Collectors 与 Serializer 共享）
std::string WideToUtf8(const std::wstring& wide);
std::string ToLowerAscii(std::string s);
std::string ToUpperAscii(std::string s);
std::string TrimNullsAndSpaces(std::string s);
std::string NormalizeDevicePathKey(std::string path);
std::string FormatHex(uint32_t value, int width);
std::string FormatHexU64(uint64_t value);
std::string FormatGuidHyphenated(const GUID& guid);
std::string FormatIsoUtcNow();

} // namespace DeviceDump
