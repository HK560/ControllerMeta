#include "tools/device_dump/DeviceDumpSerializer.h"

#include <unordered_set>

#include "DeviceFilter.h"
#include "InputDiagnostics.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;

namespace DeviceDump {
namespace {

void AddStr(Value& obj, const char* key, const std::string& val, Document::AllocatorType& a) {
    obj.AddMember(Value(key, a), Value(val.c_str(), a), a);
}

Value BuildStringArray(const std::vector<std::string>& items, Document::AllocatorType& a) {
    Value arr(kArrayType);
    for (const auto& s : items) {
        arr.PushBack(Value(s.c_str(), a), a);
    }
    return arr;
}

Value BuildUint8Array(const std::vector<uint8_t>& items, Document::AllocatorType& a) {
    Value arr(kArrayType);
    for (uint8_t v : items) {
        arr.PushBack(static_cast<unsigned>(v), a);
    }
    return arr;
}

Value SerializeHidInterface(const HidInterfaceDump& h, Document::AllocatorType& a) {
    Value obj(kObjectType);
    AddStr(obj, "path", h.path, a);
    AddStr(obj, "instanceId", h.instanceId, a);
    AddStr(obj, "containerId", h.containerIdStr, a);
    obj.AddMember("inRawInput", h.inRawInput, a);
    obj.AddMember("isGamepadClass", h.isGamepadClass, a);
    obj.AddMember("queryOpenOk", h.queryOpenOk, a);
    obj.AddMember("queryOpenErrorCode", h.queryOpenErrorCode, a);
    AddStr(obj, "queryOpenError", h.queryOpenError, a);
    obj.AddMember("readAccessOk", h.readAccessOk, a);
    obj.AddMember("readAccessErrorCode", h.readAccessErrorCode, a);
    AddStr(obj, "readAccessError", h.readAccessError, a);

    obj.AddMember("vendorId", static_cast<unsigned>(h.vendorId), a);
    obj.AddMember("productId", static_cast<unsigned>(h.productId), a);
    obj.AddMember("versionNumber", static_cast<unsigned>(h.versionNumber), a);
    AddStr(obj, "manufacturerString", h.manufacturerString, a);
    AddStr(obj, "productString", h.productString, a);
    AddStr(obj, "serialNumberString", h.serialNumberString, a);
    obj.AddMember("inputBufferCount", h.inputBufferCount, a);

    obj.AddMember("hasCaps", h.hasCaps, a);
    obj.AddMember("usagePage", static_cast<unsigned>(h.usagePage), a);
    AddStr(obj, "usagePageName", h.usagePageName, a);
    obj.AddMember("usage", static_cast<unsigned>(h.usage), a);
    AddStr(obj, "usageName", h.usageName, a);
    obj.AddMember("inputReportByteLength", static_cast<unsigned>(h.inputReportByteLength), a);
    obj.AddMember("outputReportByteLength", static_cast<unsigned>(h.outputReportByteLength), a);
    obj.AddMember("featureReportByteLength", static_cast<unsigned>(h.featureReportByteLength), a);
    obj.AddMember("numberLinkCollectionNodes", static_cast<unsigned>(h.numberLinkCollectionNodes), a);
    obj.AddMember("numberInputButtonCaps", static_cast<unsigned>(h.numberInputButtonCaps), a);
    obj.AddMember("numberInputValueCaps", static_cast<unsigned>(h.numberInputValueCaps), a);
    obj.AddMember("numberInputDataIndices", static_cast<unsigned>(h.numberInputDataIndices), a);
    obj.AddMember("numberOutputButtonCaps", static_cast<unsigned>(h.numberOutputButtonCaps), a);
    obj.AddMember("numberOutputValueCaps", static_cast<unsigned>(h.numberOutputValueCaps), a);
    obj.AddMember("numberOutputDataIndices", static_cast<unsigned>(h.numberOutputDataIndices), a);
    obj.AddMember("numberFeatureButtonCaps", static_cast<unsigned>(h.numberFeatureButtonCaps), a);
    obj.AddMember("numberFeatureValueCaps", static_cast<unsigned>(h.numberFeatureValueCaps), a);
    obj.AddMember("numberFeatureDataIndices", static_cast<unsigned>(h.numberFeatureDataIndices), a);

    obj.AddMember("inputReportIds", BuildUint8Array(h.inputReportIds, a), a);
    obj.AddMember("outputReportIds", BuildUint8Array(h.outputReportIds, a), a);
    obj.AddMember("featureReportIds", BuildUint8Array(h.featureReportIds, a), a);

    Value lcs(kArrayType);
    for (const auto& lc : h.linkCollections) {
        Value item(kObjectType);
        item.AddMember("index", static_cast<unsigned>(lc.index), a);
        item.AddMember("usagePage", static_cast<unsigned>(lc.usagePage), a);
        AddStr(item, "usagePageName", lc.usagePageName, a);
        item.AddMember("usage", static_cast<unsigned>(lc.usage), a);
        AddStr(item, "usageName", lc.usageName, a);
        item.AddMember("parent", static_cast<unsigned>(lc.parent), a);
        item.AddMember("numberOfChildren", static_cast<unsigned>(lc.numberOfChildren), a);
        item.AddMember("nextSibling", static_cast<unsigned>(lc.nextSibling), a);
        item.AddMember("firstChild", static_cast<unsigned>(lc.firstChild), a);
        item.AddMember("collectionType", static_cast<unsigned>(lc.collectionType), a);
        AddStr(item, "collectionTypeName", lc.collectionTypeName, a);
        item.AddMember("isAlias", lc.isAlias, a);
        lcs.PushBack(item, a);
    }
    obj.AddMember("linkCollections", lcs, a);

    auto serializeValueCaps = [&](const std::vector<HidValueCapDump>& caps) {
        Value arr(kArrayType);
        for (const auto& c : caps) {
            Value item(kObjectType);
            item.AddMember("usagePage", static_cast<unsigned>(c.usagePage), a);
            AddStr(item, "usagePageName", c.usagePageName, a);
            item.AddMember("usageMin", static_cast<unsigned>(c.usageMin), a);
            item.AddMember("usageMax", static_cast<unsigned>(c.usageMax), a);
            AddStr(item, "usageName", c.usageName, a);
            item.AddMember("isRange", c.isRange, a);
            item.AddMember("reportId", static_cast<unsigned>(c.reportId), a);
            item.AddMember("bitSize", static_cast<unsigned>(c.bitSize), a);
            item.AddMember("reportCount", static_cast<unsigned>(c.reportCount), a);
            item.AddMember("logicalMin", c.logicalMin, a);
            item.AddMember("logicalMax", c.logicalMax, a);
            item.AddMember("physicalMin", c.physicalMin, a);
            item.AddMember("physicalMax", c.physicalMax, a);
            item.AddMember("units", c.units, a);
            item.AddMember("isAbsolute", c.isAbsolute, a);
            item.AddMember("hasNull", c.hasNull, a);
            item.AddMember("linkCollection", static_cast<unsigned>(c.linkCollection), a);
            arr.PushBack(item, a);
        }
        return arr;
    };

    auto serializeButtonCaps = [&](const std::vector<HidButtonCapDump>& caps) {
        Value arr(kArrayType);
        for (const auto& c : caps) {
            Value item(kObjectType);
            item.AddMember("usagePage", static_cast<unsigned>(c.usagePage), a);
            AddStr(item, "usagePageName", c.usagePageName, a);
            item.AddMember("usageMin", static_cast<unsigned>(c.usageMin), a);
            item.AddMember("usageMax", static_cast<unsigned>(c.usageMax), a);
            AddStr(item, "usageName", c.usageName, a);
            item.AddMember("count", static_cast<unsigned>(c.count), a);
            item.AddMember("isRange", c.isRange, a);
            item.AddMember("reportId", static_cast<unsigned>(c.reportId), a);
            item.AddMember("dataIndexMin", static_cast<unsigned>(c.dataIndexMin), a);
            item.AddMember("dataIndexMax", static_cast<unsigned>(c.dataIndexMax), a);
            item.AddMember("linkCollection", static_cast<unsigned>(c.linkCollection), a);
            arr.PushBack(item, a);
        }
        return arr;
    };

    obj.AddMember("inputValueCaps", serializeValueCaps(h.inputValueCaps), a);
    obj.AddMember("outputValueCaps", serializeValueCaps(h.outputValueCaps), a);
    obj.AddMember("featureValueCaps", serializeValueCaps(h.featureValueCaps), a);
    obj.AddMember("inputButtonCaps", serializeButtonCaps(h.inputButtonCaps), a);
    obj.AddMember("outputButtonCaps", serializeButtonCaps(h.outputButtonCaps), a);
    obj.AddMember("featureButtonCaps", serializeButtonCaps(h.featureButtonCaps), a);
    return obj;
}

Value SerializeDevNodeFlat(const DevNodeDump& n, Document::AllocatorType& a) {
    Value obj(kObjectType);
    AddStr(obj, "instanceId", n.instanceId, a);
    AddStr(obj, "parentInstanceId", n.parentInstanceId, a);
    obj.AddMember("inContainer", n.inContainer, a);
    obj.AddMember("isPresent", n.isPresent, a);
    obj.AddMember("isStarted", n.isStarted, a);
    AddStr(obj, "statusHex", FormatHex(n.status, 8), a);
    obj.AddMember("statusFlags", BuildStringArray(n.statusFlags, a), a);
    obj.AddMember("problemCode", n.problemCode, a);
    AddStr(obj, "problemName", n.problemName, a);
    AddStr(obj, "friendlyName", n.friendlyName, a);
    AddStr(obj, "deviceDesc", n.deviceDesc, a);
    AddStr(obj, "busReportedDeviceDesc", n.busReportedDeviceDesc, a);
    AddStr(obj, "manufacturer", n.manufacturer, a);
    AddStr(obj, "className", n.className, a);
    AddStr(obj, "classGuid", n.classGuid, a);
    AddStr(obj, "enumerator", n.enumerator, a);
    AddStr(obj, "service", n.service, a);
    obj.AddMember("upperFilters", BuildStringArray(n.upperFilters, a), a);
    obj.AddMember("lowerFilters", BuildStringArray(n.lowerFilters, a), a);
    AddStr(obj, "driverKey", n.driverKey, a);
    AddStr(obj, "driverVersion", n.driverVersion, a);
    AddStr(obj, "driverDate", n.driverDate, a);
    AddStr(obj, "driverProvider", n.driverProvider, a);
    AddStr(obj, "driverInfPath", n.driverInfPath, a);
    AddStr(obj, "driverInfSection", n.driverInfSection, a);
    AddStr(obj, "locationInfo", n.locationInfo, a);
    obj.AddMember("locationPaths", BuildStringArray(n.locationPaths, a), a);
    obj.AddMember("hardwareIds", BuildStringArray(n.hardwareIds, a), a);
    obj.AddMember("compatibleIds", BuildStringArray(n.compatibleIds, a), a);
    if (n.hasDeviceAddress) {
        obj.AddMember("deviceAddress", n.deviceAddress, a);
    }
    return obj;
}

Value SerializeTreeBranch(
    size_t linkIdx,
    const std::vector<TreeNodeLink>& links,
    const std::vector<DevNodeDump>& nodes,
    std::unordered_set<size_t>& guard,
    Document::AllocatorType& a) {
    const auto& link = links[linkIdx];
    Value obj = SerializeDevNodeFlat(nodes[link.inputIndex], a);
    Value children(kArrayType);
    if (guard.insert(linkIdx).second) {
        for (size_t childIdx : link.childLinkIndices) {
            if (guard.find(childIdx) == guard.end()) {
                children.PushBack(SerializeTreeBranch(childIdx, links, nodes, guard, a), a);
            }
        }
        guard.erase(linkIdx);
    }
    obj.AddMember("children", children, a);
    return obj;
}

Value SerializeXInputSlot(const XInputSlotDump& xi, Document::AllocatorType& a) {
    Value obj(kObjectType);
    obj.AddMember("userIndex", xi.userIndex, a);
    obj.AddMember("packetNumber", xi.packetNumber, a);
    obj.AddMember("type", static_cast<unsigned>(xi.type), a);
    obj.AddMember("subType", static_cast<unsigned>(xi.subType), a);
    AddStr(obj, "subTypeName", xi.subTypeName, a);
    obj.AddMember("flags", static_cast<unsigned>(xi.flags), a);
    AddStr(obj, "flagsHex", FormatHex(xi.flags, 4), a);
    obj.AddMember("flagNames", BuildStringArray(xi.flagNames, a), a);
    obj.AddMember("supportedButtonsMask", static_cast<unsigned>(xi.supportedButtonsMask), a);
    AddStr(obj, "supportedButtonsHex", FormatHex(xi.supportedButtonsMask, 4), a);
    obj.AddMember("supportsVibration", xi.supportsVibration, a);
    obj.AddMember("leftMotorResolution", static_cast<unsigned>(xi.leftMotorResolution), a);
    obj.AddMember("rightMotorResolution", static_cast<unsigned>(xi.rightMotorResolution), a);
    obj.AddMember("batteryQueryAvailable", xi.batteryQueryAvailable, a);
    AddStr(obj, "batteryType", xi.batteryTypeName, a);
    AddStr(obj, "batteryLevel", xi.batteryLevelName, a);
    return obj;
}

Value SerializeDirectInput(const DirectInputDeviceDump& di, Document::AllocatorType& a) {
    Value obj(kObjectType);
    AddStr(obj, "instanceGuid", di.instanceGuid, a);
    AddStr(obj, "productGuid", di.productGuid, a);
    obj.AddMember("vendorId", static_cast<unsigned>(di.vendorId), a);
    obj.AddMember("productId", static_cast<unsigned>(di.productId), a);
    AddStr(obj, "productName", di.productName, a);
    AddStr(obj, "instanceName", di.instanceName, a);
    obj.AddMember("devType", di.devType, a);
    AddStr(obj, "devTypeHex", FormatHex(di.devType, 8), a);
    AddStr(obj, "devTypeName", di.devTypeName, a);
    obj.AddMember("capsFlags", di.capsFlags, a);
    AddStr(obj, "capsFlagsHex", FormatHex(di.capsFlags, 8), a);
    obj.AddMember("capsFlagNames", BuildStringArray(di.capsFlagNames, a), a);
    obj.AddMember("axes", di.axes, a);
    obj.AddMember("buttons", di.buttons, a);
    obj.AddMember("povs", di.povs, a);
    obj.AddMember("ffSamplePeriod", di.ffSamplePeriod, a);
    obj.AddMember("ffMinTimeResolution", di.ffMinTimeResolution, a);
    obj.AddMember("firmwareRevision", di.firmwareRevision, a);
    obj.AddMember("hardwareRevision", di.hardwareRevision, a);
    obj.AddMember("ffDriverVersion", di.ffDriverVersion, a);
    obj.AddMember("joystickId", di.joystickId, a);
    AddStr(obj, "hidPath", di.hidPath, a);
    obj.AddMember("isXInputIG", di.isXInputIG, a);
    AddStr(obj, "containerId", di.containerIdStr, a);
    return obj;
}

Value SerializeGameInput(const GameInputDeviceDump& gi, Document::AllocatorType& a) {
    Value obj(kObjectType);
    AddStr(obj, "id", gi.id, a);
    AddStr(obj, "displayName", gi.displayName, a);
    AddStr(obj, "pnpPath", gi.pnpPath, a);
    AddStr(obj, "containerId", gi.containerIdStr, a);
    obj.AddMember("vendorId", static_cast<unsigned>(gi.vendorId), a);
    obj.AddMember("productId", static_cast<unsigned>(gi.productId), a);
    obj.AddMember("revisionNumber", static_cast<unsigned>(gi.revisionNumber), a);
    obj.AddMember("supportedInputMask", gi.supportedInputMask, a);
    AddStr(obj, "supportedInputHex", FormatHex(gi.supportedInputMask, 8), a);
    obj.AddMember("supportedInputNames", BuildStringArray(gi.supportedInputNames, a), a);
    obj.AddMember("supportedRumbleMask", gi.supportedRumbleMask, a);
    obj.AddMember("supportedRumbleNames", BuildStringArray(gi.supportedRumbleNames, a), a);
    obj.AddMember("hasMotion", gi.hasMotion, a);
    return obj;
}

Value SerializeSteamInput(const SteamInputDeviceDump& si, Document::AllocatorType& a) {
    Value obj(kObjectType);
    obj.AddMember("handle", static_cast<uint64_t>(si.handle), a);
    AddStr(obj, "handleStr", std::to_string(si.handle), a);
    AddStr(obj, "handleHex", FormatHexU64(si.handle), a);
    AddStr(obj, "typeName", si.typeName, a);
    obj.AddMember("typeId", si.typeId, a);
    obj.AddMember("gamepadIndex", si.gamepadIndex, a);
    obj.AddMember("hasMotion", si.hasMotion, a);
    return obj;
}

Value SerializeUsbInfo(const UsbInfoDump& u, Document::AllocatorType& a) {
    Value obj(kObjectType);
    obj.AddMember("available", u.available, a);
    AddStr(obj, "reason", u.reason, a);
    AddStr(obj, "hubInstanceId", u.hubInstanceId, a);
    AddStr(obj, "usbDeviceInstanceId", u.usbDeviceInstanceId, a);
    if (!u.available) {
        return obj;
    }
    obj.AddMember("portNumber", u.portNumber, a);
    obj.AddMember("deviceAddress", static_cast<unsigned>(u.deviceAddress), a);
    obj.AddMember("speedRaw", static_cast<unsigned>(u.speedRaw), a);
    AddStr(obj, "speedName", u.speedName, a);
    obj.AddMember("bcdUsb", static_cast<unsigned>(u.bcdUsb), a);
    AddStr(obj, "bcdUsbStr", u.bcdUsbStr, a);
    obj.AddMember("bcdDevice", static_cast<unsigned>(u.bcdDevice), a);
    AddStr(obj, "bcdDeviceStr", u.bcdDeviceStr, a);
    obj.AddMember("deviceClass", static_cast<unsigned>(u.deviceClass), a);
    obj.AddMember("deviceSubClass", static_cast<unsigned>(u.deviceSubClass), a);
    obj.AddMember("deviceProtocol", static_cast<unsigned>(u.deviceProtocol), a);
    obj.AddMember("maxPacketSize0", static_cast<unsigned>(u.maxPacketSize0), a);
    obj.AddMember("numConfigurations", static_cast<unsigned>(u.numConfigurations), a);
    obj.AddMember("currentConfigurationValue", static_cast<unsigned>(u.currentConfigurationValue), a);
    obj.AddMember("connectionStatus", u.connectionStatus, a);
    AddStr(obj, "connectionStatusName", u.connectionStatusName, a);
    obj.AddMember("isHub", u.isHub, a);

    Value eps(kArrayType);
    for (const auto& ep : u.endpoints) {
        Value item(kObjectType);
        item.AddMember("endpointAddress", static_cast<unsigned>(ep.endpointAddress), a);
        AddStr(item, "endpointAddressHex", FormatHex(ep.endpointAddress, 2), a);
        AddStr(item, "direction", ep.direction, a);
        AddStr(item, "transferType", ep.transferType, a);
        item.AddMember("maxPacketSize", static_cast<unsigned>(ep.maxPacketSize), a);
        item.AddMember("bInterval", static_cast<unsigned>(ep.bInterval), a);
        item.AddMember("pollingIntervalMs", ep.pollingIntervalMs, a);
        item.AddMember("nominalPollingRateHz", ep.nominalPollingRateHz, a);
        eps.PushBack(item, a);
    }
    obj.AddMember("endpoints", eps, a);
    return obj;
}

Value SerializeControllerMetaDevice(const ControllerMetaRuntimeDump& cm, Document::AllocatorType& a) {
    Value obj(kObjectType);
    AddStr(obj, "id", cm.id, a);
    AddStr(obj, "name", cm.name, a);
    AddStr(obj, "driverName", cm.driverName, a);
    AddStr(obj, "layoutType", cm.layoutType, a);
    AddStr(obj, "protocol", cm.protocol, a);
    AddStr(obj, "dataSource", cm.dataSource, a);
    obj.AddMember("vendorId", static_cast<unsigned>(cm.vendorId), a);
    obj.AddMember("productId", static_cast<unsigned>(cm.productId), a);
    AddStr(obj, "containerId", cm.containerIdStr, a);
    obj.AddMember("isConnected", cm.isConnected, a);
    obj.AddMember("hasProfile", cm.hasProfile, a);
    obj.AddMember("hasProtocolHandler", cm.hasProtocolHandler, a);
    obj.AddMember("hasIMU", cm.hasIMU, a);
    obj.AddMember("hasNativeRumble", cm.hasNativeRumble, a);
    obj.AddMember("hasAdaptiveTriggers", cm.hasAdaptiveTriggers, a);
    obj.AddMember("supportsXInput", cm.supportsXInput, a);
    obj.AddMember("xinputIndex", cm.xinputIndex, a);
    obj.AddMember("resolvedXInputIndex", cm.resolvedXInputIndex, a);
    obj.AddMember("steamInputHandle", static_cast<uint64_t>(cm.steamInputHandle), a);
    AddStr(obj, "matchedProfile", cm.matchedProfile, a);
    AddStr(obj, "matchMode", cm.matchMode, a);
    obj.AddMember("reportRateHz", cm.reportRateHz, a);
    obj.AddMember("jitterMs", cm.jitterMs, a);
    obj.AddMember("latencyMs", cm.latencyMs, a);
    obj.AddMember("directPollActive", cm.directPollActive, a);
    obj.AddMember("hidWriteHandleOpen", cm.hidWriteHandleOpen, a);
    AddStr(obj, "pairingMethod", cm.pairingMethod, a);
    AddStr(obj, "triggerSource", cm.triggerSource, a);
    obj.AddMember("hasXInputTriggers", cm.hasXInputTriggers, a);
    return obj;
}

Value SerializeBlockedRecord(const GamepadManager::BlockedDeviceRecord& rec, Document::AllocatorType& a) {
    Value obj(kObjectType);
    AddStr(obj, "protocol", rec.protocol, a);
    AddStr(obj, "displayName", rec.displayName, a);
    AddStr(obj, "matchedRuleId", rec.matchedRuleId, a);
    AddStr(obj, "blockReason", rec.blockReason, a);
    obj.AddMember("propagateToContainer", rec.propagateToContainer, a);
    AddStr(obj, "devicePath", rec.treeInfo.devicePath, a);
    AddStr(obj, "instanceId", rec.treeInfo.instanceId, a);
    AddStr(obj, "containerId", rec.treeInfo.containerIdStr, a);
    AddStr(obj, "service", rec.treeInfo.service, a);
    obj.AddMember("vendorId", static_cast<unsigned>(rec.treeInfo.vendorId), a);
    obj.AddMember("productId", static_cast<unsigned>(rec.treeInfo.productId), a);
    return obj;
}

Value SerializePhysicalDevice(const PhysicalDeviceDump& dev, Document::AllocatorType& a) {
    Value obj(kObjectType);
    AddStr(obj, "key", dev.key, a);
    AddStr(obj, "containerId", dev.containerId, a);
    AddStr(obj, "containerIdGuid", dev.containerIdGuid, a);
    AddStr(obj, "displayName", dev.displayName, a);
    AddStr(obj, "manufacturer", dev.manufacturer, a);
    AddStr(obj, "serialNumber", dev.serialNumber, a);
    obj.AddMember("vendorId", static_cast<unsigned>(dev.vendorId), a);
    obj.AddMember("productId", static_cast<unsigned>(dev.productId), a);
    AddStr(obj, "vidHex", FormatHex(dev.vendorId, 4), a);
    AddStr(obj, "pidHex", FormatHex(dev.productId, 4), a);
    obj.AddMember("versionNumber", static_cast<unsigned>(dev.versionNumber), a);
    AddStr(obj, "bcdDeviceStr", FormatBcdVersion(dev.versionNumber), a);
    AddStr(obj, "transport", dev.transport, a);

    obj.AddMember("protocolCapabilities",
                  DeviceFilter::SerializeDeviceProtocolCapabilities(dev.protocolCapabilities, a), a);

    Value notable(kArrayType);
    for (const auto& drv : dev.notableDrivers) {
        Value d(kObjectType);
        AddStr(d, "driver", drv.driver, a);
        AddStr(d, "category", drv.category, a);
        AddStr(d, "note", drv.note, a);
        notable.PushBack(d, a);
    }
    obj.AddMember("notableDrivers", notable, a);

    obj.AddMember("usbInfo", SerializeUsbInfo(dev.usbInfo, a), a);

    std::vector<FlatTreeNodeInput> flatInputs;
    flatInputs.reserve(dev.pnpNodes.size());
    for (const auto& n : dev.pnpNodes) {
        flatInputs.push_back(FlatTreeNodeInput{ n.instanceId, n.parentInstanceId });
    }
    const auto hierarchy = BuildNodeHierarchy(flatInputs);

    Value treeRoots(kArrayType);
    std::unordered_set<size_t> guard;
    for (size_t i = 0; i < hierarchy.size(); ++i) {
        if (hierarchy[i].isRoot) {
            treeRoots.PushBack(SerializeTreeBranch(i, hierarchy, dev.pnpNodes, guard, a), a);
        }
    }
    obj.AddMember("deviceTree", treeRoots, a);

    Value flatNodes(kArrayType);
    for (const auto& n : dev.pnpNodes) {
        flatNodes.PushBack(SerializeDevNodeFlat(n, a), a);
    }
    obj.AddMember("pnpNodes", flatNodes, a);

    Value hids(kArrayType);
    for (const auto& h : dev.hidInterfaces) {
        hids.PushBack(SerializeHidInterface(h, a), a);
    }
    obj.AddMember("hidInterfaces", hids, a);

    Value cms(kArrayType);
    for (const auto& cm : dev.cmDevices) {
        cms.PushBack(SerializeControllerMetaDevice(cm, a), a);
    }
    obj.AddMember("controllerMetaDevices", cms, a);

    Value xis(kArrayType);
    for (const auto& xi : dev.xinputSlots) {
        xis.PushBack(SerializeXInputSlot(xi, a), a);
    }
    obj.AddMember("xinputSlots", xis, a);

    Value dis(kArrayType);
    for (const auto& di : dev.directInputDevices) {
        dis.PushBack(SerializeDirectInput(di, a), a);
    }
    obj.AddMember("directInputDevices", dis, a);

    Value gis(kArrayType);
    for (const auto& gi : dev.gameInputDevices) {
        gis.PushBack(SerializeGameInput(gi, a), a);
    }
    obj.AddMember("gameInputDevices", gis, a);

    Value sis(kArrayType);
    for (const auto& si : dev.steamInputDevices) {
        sis.PushBack(SerializeSteamInput(si, a), a);
    }
    obj.AddMember("steamInputDevices", sis, a);

    Value blocked(kArrayType);
    for (const auto& b : dev.blockedRecords) {
        blocked.PushBack(SerializeBlockedRecord(b, a), a);
    }
    obj.AddMember("blockedRecords", blocked, a);

    Value diags(kArrayType);
    for (const auto& d : dev.diagnostics) {
        Value item(kObjectType);
        AddStr(item, "severity", d.severity, a);
        AddStr(item, "code", d.code, a);
        Value params(kObjectType);
        for (const auto& kv : d.params) {
            AddStr(params, kv.first.c_str(), kv.second, a);
        }
        item.AddMember("params", params, a);
        diags.PushBack(item, a);
    }
    obj.AddMember("diagnostics", diags, a);
    return obj;
}

} // namespace

std::string SerializeFullDumpDocument(const FullDumpBuildInput& input) {
    Document doc;
    doc.SetObject();
    auto& a = doc.GetAllocator();

    doc.AddMember("schemaVersion", 1, a);
    AddStr(doc, "generatedAt", FormatIsoUtcNow(), a);
    doc.AddMember("scanDurationMs", input.scanDurationMs, a);
    doc.AddMember("includePhantomNodes", input.includePhantomNodes, a);
    doc.AddMember("includeAllHidSiblings", input.includeAllHidSiblings, a);

    Value summary(kObjectType);
    summary.AddMember("physicalDeviceCount", static_cast<unsigned>(input.physicalDevices.size()), a);
    summary.AddMember("hidInterfaceCount", static_cast<unsigned>(input.keptHidInterfaces.size()), a);
    summary.AddMember("xinputSlotCount", static_cast<unsigned>(input.xinputSlots.size()), a);
    summary.AddMember("directInputCount", static_cast<unsigned>(input.directInputDevices.size()), a);
    summary.AddMember("gameInputCount", static_cast<unsigned>(input.gameInputDevices.size()), a);
    summary.AddMember("steamInputCount", static_cast<unsigned>(input.steamInputDevices.size()), a);
    summary.AddMember("blockedDeviceCount", static_cast<unsigned>(input.blockedDevices.size()), a);
    doc.AddMember("summary", summary, a);

    Value devsArr(kArrayType);
    for (const auto& dev : input.physicalDevices) {
        devsArr.PushBack(SerializePhysicalDevice(dev, a), a);
    }
    doc.AddMember("devices", devsArr, a);

    Value unpaired(kObjectType);
    Value unpairedXiArr(kArrayType);
    for (const auto& xi : input.unpairedXInput) {
        unpairedXiArr.PushBack(SerializeXInputSlot(xi, a), a);
    }
    unpaired.AddMember("xinput", unpairedXiArr, a);

    Value unpairedSiArr(kArrayType);
    for (const auto& si : input.unpairedSteamInput) {
        unpairedSiArr.PushBack(SerializeSteamInput(si, a), a);
    }
    unpaired.AddMember("steamInput", unpairedSiArr, a);
    doc.AddMember("unpairedApis", unpaired, a);

    Value blockedArr(kArrayType);
    for (const auto& blk : input.blockedDevices) {
        blockedArr.PushBack(SerializeBlockedRecord(blk, a), a);
    }
    doc.AddMember("blockedDevices", blockedArr, a);

    Value env = CollectInputEnvironment(a);
    Value xiSummaryVal(kObjectType);
    xiSummaryVal.AddMember("available", input.xinputSummary.available, a);
    AddStr(xiSummaryVal, "loadedDll", input.xinputSummary.loadedDll, a);
    AddStr(xiSummaryVal, "dllVersion", input.xinputSummary.dllVersion, a);
    xiSummaryVal.AddMember("supportsGuideButton", input.xinputSummary.supportsGuideButton, a);
    xiSummaryVal.AddMember("supportsBatteryQuery", input.xinputSummary.supportsBatteryQuery, a);
    env.AddMember("xinput", xiSummaryVal, a);

    Value diSummaryVal(kObjectType);
    diSummaryVal.AddMember("available", input.directInputAvailable, a);
    diSummaryVal.AddMember("attachedCount", static_cast<unsigned>(input.directInputDevices.size()), a);
    env.AddMember("directInput", diSummaryVal, a);

    Value giSummaryVal(kObjectType);
    giSummaryVal.AddMember("runtimeUnsupported", input.gameInputRuntimeUnsupported, a);
    giSummaryVal.AddMember("deviceCount", static_cast<unsigned>(input.gameInputDevices.size()), a);
    env.AddMember("gameInput", giSummaryVal, a);

    Value steamSummaryVal(kObjectType);
    steamSummaryVal.AddMember("isSteamBuild", input.isSteamBuild, a);
    steamSummaryVal.AddMember("isAvailable", input.isSteamAvailable, a);
    steamSummaryVal.AddMember("controllerCount", static_cast<unsigned>(input.steamInputDevices.size()), a);
    env.AddMember("steam", steamSummaryVal, a);

    Value cmEnvVal(kObjectType);
    cmEnvVal.AddMember("unifiedRecognitionEnabled", input.unifiedEnabled, a);
    cmEnvVal.AddMember("unifiedRecognitionDegraded", input.unifiedDegraded, a);
    cmEnvVal.AddMember("directHidMode", input.directHidMode, a);
    cmEnvVal.AddMember("crossProtocolAssistsEnabled", input.crossProtocolAssists, a);
    cmEnvVal.AddMember("filterRuleCount", static_cast<unsigned>(input.filterRuleCount), a);
    cmEnvVal.AddMember("activeManagedCount", static_cast<unsigned>(input.activeManagedCount), a);
    env.AddMember("controllerMeta", cmEnvVal, a);

    doc.AddMember("environment", env, a);

    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    doc.Accept(writer);
    return buf.GetString();
}

} // namespace DeviceDump
