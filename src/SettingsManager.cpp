#include "SettingsManager.h"

#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <string_view>
#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"
#include "Utils.h"

using namespace rapidjson;

namespace {
bool IsBackendManagedSettingsKey(const std::string_view key) {
    return key == "auto_check_update" ||
           key == "background_push" ||
           key == "minimize_to_tray" ||
           key == "overlay_port" ||
           key == "gameinput_interval_us" ||
           key == "latency_algorithm" ||
           key == "unified_device_recognition_enabled" ||
           key == "steam_input_vdf_installed" ||
           key == "steam_input_vdf_installed_appid" ||
           key == "steam_input_vdf_installed_accountid" ||
           key == "steam_input_vdf_install_signature" ||
           key == "main_window_placement" ||
           key == "desktop_overlays" ||
           key == "gyro_bias";
}

void CaptureFrontendSettingsMirror(const Document& source, std::string& outJson) {
    outJson.clear();

    if (!source.IsObject()) {
        return;
    }

    Document mirror;
    mirror.SetObject();
    auto& alloc = mirror.GetAllocator();

    for (auto it = source.MemberBegin(); it != source.MemberEnd(); ++it) {
        const std::string_view key(it->name.GetString(), it->name.GetStringLength());
        if (IsBackendManagedSettingsKey(key)) {
            continue;
        }

        Value keyCopy(it->name.GetString(), static_cast<SizeType>(it->name.GetStringLength()), alloc);
        if (key == "frontend_local_storage" && it->value.IsObject()) {
            Value storage(kObjectType);
            for (auto setting = it->value.MemberBegin(); setting != it->value.MemberEnd(); ++setting) {
                if (std::string_view(setting->name.GetString(), setting->name.GetStringLength()) == "user-bg-image") {
                    continue;
                }
                Value settingKey(setting->name.GetString(),
                                 static_cast<SizeType>(setting->name.GetStringLength()), alloc);
                Value settingValue;
                settingValue.CopyFrom(setting->value, alloc);
                storage.AddMember(settingKey, settingValue, alloc);
            }
            mirror.AddMember(keyCopy, storage, alloc);
            continue;
        }

        Value valueCopy;
        valueCopy.CopyFrom(it->value, alloc);
        mirror.AddMember(keyCopy, valueCopy, alloc);
    }

    if (mirror.MemberCount() == 0) {
        return;
    }

    StringBuffer buffer;
    Writer<StringBuffer> writer(buffer);
    mirror.Accept(writer);
    outJson.assign(buffer.GetString(), buffer.GetSize());
}

void MergeFrontendSettingsMirror(Document& destination, const std::string& mirrorJson) {
    if (mirrorJson.empty()) {
        return;
    }

    Document mirror;
    mirror.Parse(mirrorJson.c_str());
    if (mirror.HasParseError() || !mirror.IsObject()) {
        return;
    }

    auto& alloc = destination.GetAllocator();
    for (auto it = mirror.MemberBegin(); it != mirror.MemberEnd(); ++it) {
        const std::string_view key(it->name.GetString(), it->name.GetStringLength());
        if (IsBackendManagedSettingsKey(key) || destination.HasMember(it->name.GetString())) {
            continue;
        }

        Value keyCopy(it->name.GetString(), static_cast<SizeType>(it->name.GetStringLength()), alloc);
        Value valueCopy;
        valueCopy.CopyFrom(it->value, alloc);
        destination.AddMember(keyCopy, valueCopy, alloc);
    }
}

Value BuildMainWindowPlacementJson(const MainWindowPlacementSettings& placement, Document::AllocatorType& alloc) {
    Value mainWindowPlacementObj(kObjectType);
    mainWindowPlacementObj.AddMember("valid", placement.valid, alloc);
    mainWindowPlacementObj.AddMember("x", placement.x, alloc);
    mainWindowPlacementObj.AddMember("y", placement.y, alloc);
    mainWindowPlacementObj.AddMember("width", placement.width, alloc);
    mainWindowPlacementObj.AddMember("height", placement.height, alloc);
    mainWindowPlacementObj.AddMember("maximized", placement.maximized, alloc);
    return mainWindowPlacementObj;
}
}

SettingsManager& SettingsManager::Get() {
    static SettingsManager instance;
    return instance;
}

void SettingsManager::SetAppDataDir(std::wstring appDataDir) {
    m_appDataDirOverride = std::move(appDataDir);
}

std::wstring SettingsManager::GetAppDataDir() const {
    if (!m_appDataDirOverride.empty()) {
        return m_appDataDirOverride;
    }

    wchar_t appData[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, appData))) {
        return std::wstring(appData) + L"\\ControllerMeta";
    }
    return L"";
}

std::wstring SettingsManager::GetSettingsPath() const {
    return GetAppDataDir() + L"\\settings.json";
}

void SettingsManager::SaveToFile() {
    Document doc;
    doc.SetObject();
    auto& a = doc.GetAllocator();
    MergeFrontendSettingsMirror(doc, m_frontendSettingsMirrorJson);

    doc.AddMember("auto_check_update", autoCheckUpdate, a);
    doc.AddMember("background_push", backgroundPushEnabled, a);
    doc.AddMember("minimize_to_tray", minimizeToTrayEnabled, a);
    doc.AddMember("overlay_port", overlayPort, a);
    doc.AddMember("gameinput_interval_us", gameInputIntervalUs, a);
    doc.AddMember("latency_algorithm", latencyAlgorithm, a);
    doc.AddMember("unified_device_recognition_enabled", unifiedDeviceRecognitionEnabled, a);
    doc.AddMember("steam_input_vdf_installed", steamInputVdfInstalled, a);
    doc.AddMember("steam_input_vdf_installed_appid", steamInputVdfInstalledAppId, a);
    doc.AddMember("steam_input_vdf_installed_accountid", steamInputVdfInstalledAccountId, a);
    doc.AddMember("steam_input_vdf_install_signature", Value(steamInputVdfInstallSignature.c_str(), a), a);
    Value mainWindowPlacementObj = BuildMainWindowPlacementJson(mainWindowPlacement, a);
    doc.AddMember("main_window_placement", mainWindowPlacementObj, a);

    Value desktopOverlays(kArrayType);
    for (const auto& overlay : m_desktopOverlays) {
        Value item(kObjectType);
        item.AddMember("id", Value(overlay.id.c_str(), a), a);
        item.AddMember("templateId", Value(overlay.templateId.c_str(), a), a);
        item.AddMember("route", Value(overlay.route.c_str(), a), a);
        item.AddMember("x", overlay.x, a);
        item.AddMember("y", overlay.y, a);
        item.AddMember("width", overlay.width, a);
        item.AddMember("height", overlay.height, a);
        item.AddMember("alwaysOnTop", overlay.alwaysOnTop, a);
        desktopOverlays.PushBack(item, a);
    }
    doc.AddMember("desktop_overlays", desktopOverlays, a);

    std::map<std::string, GyroBiasData> gyroBiasSnapshot;
    {
        std::lock_guard<std::mutex> lock(m_gyroBiasMutex);
        gyroBiasSnapshot = m_gyroBiasMap;
    }

    // 保存陀螺仪零偏数据
    Value gyroBiasObj(kObjectType);
    for (const auto& [deviceId, bias] : gyroBiasSnapshot) {
        Value biasObj(kObjectType);
        biasObj.AddMember("biasX", bias.biasX, a);
        biasObj.AddMember("biasY", bias.biasY, a);
        biasObj.AddMember("biasZ", bias.biasZ, a);
        biasObj.AddMember("timestamp", bias.timestamp, a);

        Value keyVal(deviceId.c_str(), a);
        gyroBiasObj.AddMember(keyVal, biasObj, a);
    }
    doc.AddMember("gyro_bias", gyroBiasObj, a);

    // 保存设备屏蔽过滤规则
    std::vector<DeviceFilterRule> filterRulesSnapshot;
    {
        std::lock_guard<std::mutex> lock(m_deviceFilterMutex);
        filterRulesSnapshot = m_deviceFilterRules;
    }
    Value filterRulesArr(kArrayType);
    for (const auto& rule : filterRulesSnapshot) {
        Value item;
        DeviceFilter::SerializeRuleToJson(rule, item, a);
        filterRulesArr.PushBack(item, a);
    }
    doc.AddMember("device_filter_rules", filterRulesArr, a);

    StringBuffer buffer;
    Writer<StringBuffer> writer(buffer);
    doc.Accept(writer);

    std::wstring path = GetSettingsPath();
    if (!path.empty()) {
        // 保存可能发生在运行期（定时器、设置变更）：目录不可用时只放弃本次保存，
        // 不要抛异常中断调用方。
        DWORD directoryError = ERROR_SUCCESS;
        if (!EnsureDirectoryExists(GetAppDataDir(), directoryError)) return;
        std::ofstream ofs(path, std::ios::out | std::ios::trunc | std::ios::binary);
        if (ofs) {
            ofs.write(buffer.GetString(), buffer.GetSize());
            if (ofs) m_frontendSettingsNeedsRewrite = false;
        }
    }
}

void SettingsManager::LoadFromFile() {
    std::wstring path = GetSettingsPath();
    if (path.empty()) return;

    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return;

    std::string contents((std::istreambuf_iterator<char>(ifs)),
                          std::istreambuf_iterator<char>());

    Document doc;
    doc.Parse(contents.c_str());
    if (doc.HasParseError() || !doc.IsObject()) return;
    m_frontendSettingsNeedsRewrite =
        doc.HasMember("frontend_local_storage") && doc["frontend_local_storage"].IsObject() &&
        doc["frontend_local_storage"].HasMember("user-bg-image");
    CaptureFrontendSettingsMirror(doc, m_frontendSettingsMirrorJson);

    if (doc.HasMember("frontend_local_storage") && doc["frontend_local_storage"].IsObject()) {
        const auto& storage = doc["frontend_local_storage"];
        if (storage.HasMember("user-theme") && storage["user-theme"].IsString()) {
            appTheme = storage["user-theme"].GetString();
        }
    }

    if (doc.HasMember("auto_check_update") && doc["auto_check_update"].IsBool()) {
        autoCheckUpdate = doc["auto_check_update"].GetBool();
    }
    if (doc.HasMember("background_push") && doc["background_push"].IsBool()) {
        backgroundPushEnabled = doc["background_push"].GetBool();
    }
    if (doc.HasMember("minimize_to_tray") && doc["minimize_to_tray"].IsBool()) {
        minimizeToTrayEnabled = doc["minimize_to_tray"].GetBool();
    }
    if (doc.HasMember("overlay_port") && doc["overlay_port"].IsInt()) {
        overlayPort = doc["overlay_port"].GetInt();
    }
    if (doc.HasMember("gameinput_interval_us") && doc["gameinput_interval_us"].IsUint()) {
        gameInputIntervalUs = doc["gameinput_interval_us"].GetUint();
    }
    if (doc.HasMember("latency_algorithm") && doc["latency_algorithm"].IsInt()) {
        latencyAlgorithm = doc["latency_algorithm"].GetInt();
    }
    if (doc.HasMember("unified_device_recognition_enabled") && doc["unified_device_recognition_enabled"].IsBool()) {
        unifiedDeviceRecognitionEnabled = doc["unified_device_recognition_enabled"].GetBool();
    }
    if (doc.HasMember("steam_input_vdf_installed") && doc["steam_input_vdf_installed"].IsBool()) {
        steamInputVdfInstalled = doc["steam_input_vdf_installed"].GetBool();
    }
    if (doc.HasMember("steam_input_vdf_installed_appid") && doc["steam_input_vdf_installed_appid"].IsUint()) {
        steamInputVdfInstalledAppId = doc["steam_input_vdf_installed_appid"].GetUint();
    }
    if (doc.HasMember("steam_input_vdf_installed_accountid") && doc["steam_input_vdf_installed_accountid"].IsUint()) {
        steamInputVdfInstalledAccountId = doc["steam_input_vdf_installed_accountid"].GetUint();
    }
    if (doc.HasMember("steam_input_vdf_install_signature") && doc["steam_input_vdf_install_signature"].IsString()) {
        steamInputVdfInstallSignature = doc["steam_input_vdf_install_signature"].GetString();
    }
    if (doc.HasMember("main_window_placement") && doc["main_window_placement"].IsObject()) {
        const Value& placementObj = doc["main_window_placement"];
        MainWindowPlacementSettings loadedPlacement;
        if (placementObj.HasMember("valid") && placementObj["valid"].IsBool()) {
            loadedPlacement.valid = placementObj["valid"].GetBool();
        }
        if (placementObj.HasMember("x") && placementObj["x"].IsInt()) {
            loadedPlacement.x = placementObj["x"].GetInt();
        }
        if (placementObj.HasMember("y") && placementObj["y"].IsInt()) {
            loadedPlacement.y = placementObj["y"].GetInt();
        }
        if (placementObj.HasMember("width") && placementObj["width"].IsInt()) {
            loadedPlacement.width = placementObj["width"].GetInt();
        }
        if (placementObj.HasMember("height") && placementObj["height"].IsInt()) {
            loadedPlacement.height = placementObj["height"].GetInt();
        }
        if (placementObj.HasMember("maximized") && placementObj["maximized"].IsBool()) {
            loadedPlacement.maximized = placementObj["maximized"].GetBool();
        }
        mainWindowPlacement = loadedPlacement;
    }

    if (doc.HasMember("desktop_overlays") && doc["desktop_overlays"].IsArray()) {
        m_desktopOverlays.clear();
        for (const auto& item : doc["desktop_overlays"].GetArray()) {
            if (!item.IsObject()) continue;

            DesktopOverlaySettings overlay;
            if (item.HasMember("id") && item["id"].IsString()) overlay.id = item["id"].GetString();
            if (item.HasMember("templateId") && item["templateId"].IsString()) overlay.templateId = item["templateId"].GetString();
            if (item.HasMember("route") && item["route"].IsString()) overlay.route = item["route"].GetString();
            if (item.HasMember("x") && item["x"].IsInt()) overlay.x = item["x"].GetInt();
            if (item.HasMember("y") && item["y"].IsInt()) overlay.y = item["y"].GetInt();
            if (item.HasMember("width") && item["width"].IsInt()) overlay.width = item["width"].GetInt();
            if (item.HasMember("height") && item["height"].IsInt()) overlay.height = item["height"].GetInt();
            if (item.HasMember("alwaysOnTop") && item["alwaysOnTop"].IsBool()) overlay.alwaysOnTop = item["alwaysOnTop"].GetBool();

            if (!overlay.id.empty()) {
                m_desktopOverlays.push_back(std::move(overlay));
            }
        }
    }

    if (doc.HasMember("device_filter_rules") && doc["device_filter_rules"].IsArray()) {
        std::vector<DeviceFilterRule> loadedRules;
        for (const auto& item : doc["device_filter_rules"].GetArray()) {
            DeviceFilterRule rule;
            if (DeviceFilter::DeserializeRuleFromJson(item, rule)) {
                loadedRules.push_back(std::move(rule));
            }
        }
        std::lock_guard<std::mutex> lock(m_deviceFilterMutex);
        m_deviceFilterRules = std::move(loadedRules);
    }

    // 加载陀螺仪零偏数据
    if (doc.HasMember("gyro_bias") && doc["gyro_bias"].IsObject()) {
        std::map<std::string, GyroBiasData> loadedBiases;
        const Value& gyroBiasObj = doc["gyro_bias"];
        for (auto it = gyroBiasObj.MemberBegin(); it != gyroBiasObj.MemberEnd(); ++it) {
            std::string deviceId = it->name.GetString();
            const Value& biasObj = it->value;

            if (biasObj.IsObject()) {
                GyroBiasData bias;
                if (biasObj.HasMember("biasX") && biasObj["biasX"].IsNumber()) {
                    bias.biasX = biasObj["biasX"].GetFloat();
                }
                if (biasObj.HasMember("biasY") && biasObj["biasY"].IsNumber()) {
                    bias.biasY = biasObj["biasY"].GetFloat();
                }
                if (biasObj.HasMember("biasZ") && biasObj["biasZ"].IsNumber()) {
                    bias.biasZ = biasObj["biasZ"].GetFloat();
                }
                if (biasObj.HasMember("timestamp") && biasObj["timestamp"].IsUint64()) {
                    bias.timestamp = biasObj["timestamp"].GetUint64();
                }
                loadedBiases[deviceId] = bias;
            }
        }
        std::lock_guard<std::mutex> lock(m_gyroBiasMutex);
        m_gyroBiasMap = std::move(loadedBiases);
    }
}

void SettingsManager::SaveFrontendSettings(const std::string& jsonUtf8) {
    Document frontendDoc;
    frontendDoc.Parse(jsonUtf8.c_str());
    if (frontendDoc.HasParseError() || !frontendDoc.IsObject()) return;

    if (frontendDoc.HasMember("frontend_local_storage") && frontendDoc["frontend_local_storage"].IsObject()) {
        const auto& storage = frontendDoc["frontend_local_storage"];
        if (storage.HasMember("user-theme") && storage["user-theme"].IsString()) {
            appTheme = storage["user-theme"].GetString();
        }
    }

    std::string nextMirror;
    CaptureFrontendSettingsMirror(frontendDoc, nextMirror);
    if (nextMirror == m_frontendSettingsMirrorJson && !m_frontendSettingsNeedsRewrite) return;

    m_frontendSettingsMirrorJson = std::move(nextMirror);
    SaveToFile();
}

std::string SettingsManager::LoadFrontendSettings() {
    return m_frontendSettingsMirrorJson;
}

// ─── 陀螺仪零偏管理实现 ─────────────────────────

void SettingsManager::SaveGyroBias(const std::string& deviceId, const GyroBiasData& bias) {
    {
        std::lock_guard<std::mutex> lock(m_gyroBiasMutex);
        m_gyroBiasMap[deviceId] = bias;
    }
    SaveToFile();
}

GyroBiasData SettingsManager::LoadGyroBias(const std::string& deviceId) {
    std::lock_guard<std::mutex> lock(m_gyroBiasMutex);
    auto it = m_gyroBiasMap.find(deviceId);
    if (it != m_gyroBiasMap.end()) {
        return it->second;
    }
    return GyroBiasData{}; // 返回默认值（全零）
}

void SettingsManager::ClearGyroBias(const std::string& deviceId) {
    {
        std::lock_guard<std::mutex> lock(m_gyroBiasMutex);
        m_gyroBiasMap.erase(deviceId);
    }
    SaveToFile();
}

void SettingsManager::SetDesktopOverlays(std::vector<DesktopOverlaySettings> overlays) {
    m_desktopOverlays = std::move(overlays);
    SaveToFile();
}

std::vector<DeviceFilterRule> SettingsManager::GetDeviceFilterRules() const {
    std::lock_guard<std::mutex> lock(m_deviceFilterMutex);
    return m_deviceFilterRules;
}

void SettingsManager::SetDeviceFilterRules(std::vector<DeviceFilterRule> rules) {
    {
        std::lock_guard<std::mutex> lock(m_deviceFilterMutex);
        m_deviceFilterRules = std::move(rules);
    }
    SaveToFile();
}
