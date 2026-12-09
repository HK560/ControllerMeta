#pragma once

#include <string>
#include <optional>
#include <map>
#include <cstdint>
#include <mutex>

// Device database entry: stores display name and layout type per VID/PID.
// Used for display purposes only; does not affect axis/button mapping logic.
struct DeviceDbEntry {
    std::string name;    // Custom display name override (empty = use OS friendly name)
    std::string layout;  // "xbox" / "playstation" / "nintendo" / "generic"
};

// DeviceDatabase: singleton, maintains a two-tier VID/PID → name/layout map.
// Tier 1 (builtin): hardcoded in source, shipped with the executable.
// Tier 2 (user):    loaded from user_devices.json in AppData, user-editable via UI.
// Lookup priority: user entries override builtin entries.
class DeviceDatabase {
public:
    DeviceDatabase() = default;
    ~DeviceDatabase() = default;

    static DeviceDatabase& Instance();

    // Initialize builtin table and load user overrides from appDataDir\user_devices.json
    bool Initialize(const std::wstring& appDataDir);

    // Lookup by VID+PID: returns user entry if exists, else builtin entry, else nullopt
    std::optional<DeviceDbEntry> Lookup(uint16_t vid, uint16_t pid) const;

    // Query user entry specifically (for UI display)
    std::optional<DeviceDbEntry> GetUserEntry(uint16_t vid, uint16_t pid) const;

    // Query builtin entry specifically
    std::optional<DeviceDbEntry> GetBuiltinEntry(uint16_t vid, uint16_t pid) const;

    // Save a user device entry (creates or updates). Writes to user_devices.json.
    bool SaveUserEntry(uint16_t vid, uint16_t pid, const std::string& name, const std::string& layout);

    // Delete a user device entry. Writes to user_devices.json.
    bool DeleteUserEntry(uint16_t vid, uint16_t pid);

private:
    std::wstring m_appDataDir;
    mutable std::mutex m_mutex;
    std::map<uint32_t, DeviceDbEntry> m_builtinEntries;
    std::map<uint32_t, DeviceDbEntry> m_userEntries;

    void InitBuiltinEntries();
    bool LoadUserEntries();
    bool SaveUserEntriesToDisk();

    static uint32_t MakeKey(uint16_t vid, uint16_t pid) {
        return (static_cast<uint32_t>(vid) << 16) | pid;
    }
};

extern DeviceDatabase g_deviceDatabase;
