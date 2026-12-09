#include "DeviceDatabase.h"
#include "Logger.h"

#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"

#include <fstream>
#include <string>
#include <sstream>
#include <iomanip>

DeviceDatabase g_deviceDatabase;

DeviceDatabase& DeviceDatabase::Instance() {
    return g_deviceDatabase;
}

// 内置默认设备映射表（随可执行文件编译）
void DeviceDatabase::InitBuiltinEntries() {
    struct BuiltinDef { uint16_t vid; uint16_t pid; const char* name; const char* layout; };
    static const BuiltinDef kBuiltins[] = {
        { 0x054C, 0x05C4, "DualShock 4",               "ds4" },
        { 0x054C, 0x09CC, "DualShock 4 v2",            "ds4" },
        { 0x054C, 0x0BA0, "DualShock 4 USB Receiver",  "ds4" },
        { 0x054C, 0x0CE6, "DualSense",                 "ds5" },
        { 0x054C, 0x0DF2, "DualSense Edge",            "dse" },
        { 0x045E, 0x028E, "Xbox 360 Controller",       "xbox" },
        { 0x045E, 0x02DD, "Xbox One Controller",       "xbox" },
        { 0x045E, 0x02FD, "Xbox One S Controller",     "xbox" },
        { 0x045E, 0x0B12, "Xbox Series X/S Controller","xbox" },
        { 0x057E, 0x2009, "Switch Pro Controller",     "nintendo" },
        { 0x057E, 0x200E, "Switch Joy-Con (Pair)",     "nintendo" },
    };

    m_builtinEntries.clear();
    for (const auto& def : kBuiltins) {
        DeviceDbEntry entry;
        entry.name = def.name;
        entry.layout = def.layout;
        m_builtinEntries[MakeKey(def.vid, def.pid)] = entry;
    }
    LogToFrontend("[DeviceDB] Initialized " + std::to_string(m_builtinEntries.size()) + " builtin entries", "info");
}

bool DeviceDatabase::LoadUserEntries() {
    std::wstring path = m_appDataDir + L"\\user_devices.json";

    std::ifstream f(path, std::ios::binary);
    if (!f.good()) {
        LogToFrontend("[DeviceDB] No user_devices.json found (first run)", "debug");
        return true;
    }

    std::string content((std::istreambuf_iterator<char>(f)),
                         std::istreambuf_iterator<char>());

    rapidjson::Document doc;
    doc.Parse(content.c_str());

    if (doc.HasParseError() || !doc.IsArray()) {
        LogToFrontend("[DeviceDB] Parse error in user_devices.json", "error");
        return false;
    }

    m_userEntries.clear();
    int count = 0;
    for (const auto& item : doc.GetArray()) {
        if (!item.IsObject()) continue;
        if (!item.HasMember("vid") || !item["vid"].IsString()) continue;
        if (!item.HasMember("pid") || !item["pid"].IsString()) continue;

        uint16_t vid = static_cast<uint16_t>(
            std::stoul(item["vid"].GetString(), nullptr, 16));
        uint16_t pid = static_cast<uint16_t>(
            std::stoul(item["pid"].GetString(), nullptr, 16));

        DeviceDbEntry entry;
        if (item.HasMember("name") && item["name"].IsString())
            entry.name = item["name"].GetString();
        if (item.HasMember("layout") && item["layout"].IsString())
            entry.layout = item["layout"].GetString();

        m_userEntries[MakeKey(vid, pid)] = entry;
        count++;
    }

    LogToFrontend("[DeviceDB] Loaded " + std::to_string(count) + " user entries", "info");
    return true;
}

bool DeviceDatabase::SaveUserEntriesToDisk() {
    std::wstring path = m_appDataDir + L"\\user_devices.json";

    rapidjson::Document doc;
    doc.SetArray();
    auto& a = doc.GetAllocator();

    for (const auto& [key, entry] : m_userEntries) {
        uint16_t vid = static_cast<uint16_t>(key >> 16);
        uint16_t pid = static_cast<uint16_t>(key & 0xFFFF);

        std::ostringstream vidStr, pidStr;
        vidStr << std::uppercase << std::hex << std::setfill('0') << std::setw(4) << vid;
        pidStr << std::uppercase << std::hex << std::setfill('0') << std::setw(4) << pid;

        rapidjson::Value obj(rapidjson::kObjectType);
        obj.AddMember("vid", rapidjson::Value(vidStr.str().c_str(), a), a);
        obj.AddMember("pid", rapidjson::Value(pidStr.str().c_str(), a), a);
        obj.AddMember("name", rapidjson::Value(entry.name.c_str(), a), a);
        obj.AddMember("layout", rapidjson::Value(entry.layout.c_str(), a), a);
        doc.PushBack(obj.Move(), a);
    }

    rapidjson::StringBuffer buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buf);
    doc.Accept(writer);

    std::ofstream f(path, std::ios::out | std::ios::trunc);
    if (!f.good()) {
        LogToFrontend("[DeviceDB] Failed to write user_devices.json", "error");
        return false;
    }
    f << buf.GetString();
    return true;
}

bool DeviceDatabase::Initialize(const std::wstring& appDataDir) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_appDataDir = appDataDir;
    InitBuiltinEntries();
    LoadUserEntries();
    return true;
}

std::optional<DeviceDbEntry> DeviceDatabase::Lookup(uint16_t vid, uint16_t pid) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    uint32_t key = MakeKey(vid, pid);

    // 用户自定义映射优先于内置映射
    auto uit = m_userEntries.find(key);
    if (uit != m_userEntries.end()) return uit->second;

    auto bit = m_builtinEntries.find(key);
    if (bit != m_builtinEntries.end()) return bit->second;

    return std::nullopt;
}

std::optional<DeviceDbEntry> DeviceDatabase::GetUserEntry(uint16_t vid, uint16_t pid) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_userEntries.find(MakeKey(vid, pid));
    if (it == m_userEntries.end()) return std::nullopt;
    return it->second;
}

std::optional<DeviceDbEntry> DeviceDatabase::GetBuiltinEntry(uint16_t vid, uint16_t pid) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_builtinEntries.find(MakeKey(vid, pid));
    if (it == m_builtinEntries.end()) return std::nullopt;
    return it->second;
}

bool DeviceDatabase::SaveUserEntry(uint16_t vid, uint16_t pid, const std::string& name, const std::string& layout) {
    std::lock_guard<std::mutex> lock(m_mutex);
    DeviceDbEntry entry;
    entry.name = name;
    entry.layout = layout;
    m_userEntries[MakeKey(vid, pid)] = entry;

    bool ok = SaveUserEntriesToDisk();
    if (ok) {
        LogToFrontend("[DeviceDB] Saved user entry: " + name + " (VID:" +
            std::to_string(vid) + " PID:" + std::to_string(pid) + ")", "info");
    }
    return ok;
}

bool DeviceDatabase::DeleteUserEntry(uint16_t vid, uint16_t pid) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_userEntries.find(MakeKey(vid, pid));
    if (it == m_userEntries.end()) return true; // Already absent

    m_userEntries.erase(it);
    bool ok = SaveUserEntriesToDisk();
    if (ok) {
        LogToFrontend("[DeviceDB] Deleted user entry (VID:" +
            std::to_string(vid) + " PID:" + std::to_string(pid) + ")", "info");
    }
    return ok;
}
