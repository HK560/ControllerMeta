#pragma once

#include <string>
#include <vector>

#include "tools/device_dump/DeviceDumpModels.h"

namespace DeviceDump {

struct FullDumpBuildInput {
    double scanDurationMs = 0.0;
    bool includePhantomNodes = false;
    bool includeAllHidSiblings = true;
    std::vector<PhysicalDeviceDump> physicalDevices;
    std::vector<HidInterfaceDump> keptHidInterfaces;
    std::vector<XInputSlotDump> xinputSlots;
    std::vector<DirectInputDeviceDump> directInputDevices;
    std::vector<GameInputDeviceDump> gameInputDevices;
    std::vector<SteamInputDeviceDump> steamInputDevices;
    std::vector<XInputSlotDump> unpairedXInput;
    std::vector<SteamInputDeviceDump> unpairedSteamInput;
    std::vector<GamepadManager::BlockedDeviceRecord> blockedDevices;

    XInputRuntimeSummary xinputSummary;
    bool directInputAvailable = false;
    bool gameInputRuntimeUnsupported = false;
    bool isSteamBuild = false;
    bool isSteamAvailable = false;
    bool unifiedEnabled = true;
    bool unifiedDegraded = false;
    bool directHidMode = true;
    bool crossProtocolAssists = true;
    size_t filterRuleCount = 0;
    size_t activeManagedCount = 0;
};

std::string SerializeFullDumpDocument(const FullDumpBuildInput& input);

} // namespace DeviceDump
