#ifdef CM_STEAM_BUILD
#include "SteamServiceImpl.h"
#include "SteamInputSessionFilter.h"
#include "Logger.h"
#include "SettingsManager.h"
#define NOMINMAX
#include <Windows.h>
#include "steam_api.h"
#include <cstdio>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>
#include <optional>
namespace {

// ── 成就定义（须与 Steamworks 后台配置一致） ──────────────────────────
#define _ACH_ID(id, name) { id, #id, name, "", 0, 0 }

enum EAchievements {
    ACH_CTR_CONNECTED = 0,
    ACH_CTR_FIRSTRUN  = 1,
    ACH_CTR_CONTRA_CODE = 2,
};

struct AchievementDef {
    int         m_eAchievementID;
    const char* m_pchAchievementID;
    char        m_rgchName[128];
    char        m_rgchDescription[256];
    bool        m_bAchieved;
    int         m_iIconImage;
};

static AchievementDef g_Achievements[] = {
    _ACH_ID(ACH_CTR_CONNECTED, "First Connection"),
    _ACH_ID(ACH_CTR_FIRSTRUN, "First Run"),
    _ACH_ID(ACH_CTR_CONTRA_CODE, "Contra Code"),
};
static constexpr int k_nAchievementCount = sizeof(g_Achievements) / sizeof(g_Achievements[0]);
static constexpr uint32_t kSteamInputConfigsAppId = 241100;

enum class VdfDestinationKind {
    InGameActions,
    ControllerConfig,
};

struct SteamInputVdfSource {
    std::filesystem::path sourcePath;
    std::filesystem::path relativePath;
    VdfDestinationKind destinationKind = VdfDestinationKind::ControllerConfig;
};

std::string WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), out.data(), size, nullptr, nullptr);
    return out;
}

std::optional<std::filesystem::path> ReadSteamPathFromRegistry(const wchar_t* valueName) {
    wchar_t steamPath[1024] = {};
    DWORD sizeBytes = sizeof(steamPath);
    const LSTATUS status = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Valve\\Steam",
        valueName,
        RRF_RT_REG_SZ,
        nullptr,
        steamPath,
        &sizeBytes);
    if (status != ERROR_SUCCESS || steamPath[0] == L'\0') {
        return std::nullopt;
    }
    return std::filesystem::path(steamPath);
}

bool IsPlausibleSteamClientRoot(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::exists(path / "steam.exe", ec) ||
           std::filesystem::exists(path / "steamapps", ec) ||
           std::filesystem::exists(path / "controller_config", ec);
}

std::optional<std::filesystem::path> GetSteamClientRootPath() {
    for (const wchar_t* valueName : { L"SteamPath", L"InstallPath" }) {
        auto path = ReadSteamPathFromRegistry(valueName);
        if (!path.has_value()) {
            continue;
        }

        std::error_code ec;
        auto absolute = std::filesystem::weakly_canonical(path.value(), ec);
        if (ec) {
            absolute = std::filesystem::absolute(path.value(), ec);
        }
        if (ec) {
            absolute = path.value();
        }

        if (IsPlausibleSteamClientRoot(absolute)) {
            return absolute;
        }
    }

    return std::nullopt;
}

void AppendUniquePath(std::vector<std::filesystem::path>& paths, std::filesystem::path candidate) {
    if (std::find(paths.begin(), paths.end(), candidate) == paths.end()) {
        paths.push_back(std::move(candidate));
    }
}

std::string TrimAsciiWhitespace(std::string value) {
    if (value.size() >= 3 &&
        static_cast<unsigned char>(value[0]) == 0xEF &&
        static_cast<unsigned char>(value[1]) == 0xBB &&
        static_cast<unsigned char>(value[2]) == 0xBF) {
        value.erase(0, 3);
    }

    const auto begin = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    const auto end = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();

    if (begin >= end) {
        return {};
    }
    return std::string(begin, end);
}

bool HasRootVdfKey(const std::string& line, const char* key) {
    const std::string quotedKey = std::string("\"") + key + "\"";
    return line.rfind(quotedKey, 0) == 0 || line.rfind(key, 0) == 0;
}

bool IsSteamInputActionManifestFile(const std::filesystem::path& manifestPath) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(manifestPath, ec)) {
        return false;
    }

    std::ifstream input(manifestPath);
    if (!input.is_open()) {
        return false;
    }

    std::string line;
    for (int lineNumber = 0; lineNumber < 16 && std::getline(input, line); ++lineNumber) {
        const auto trimmed = TrimAsciiWhitespace(line);
        if (trimmed.empty()) {
            continue;
        }
        return HasRootVdfKey(trimmed, "Action Manifest");
    }

    return false;
}

std::vector<std::filesystem::path> BuildActionManifestCandidates() {
    std::vector<std::filesystem::path> candidates;
    const auto cwd = std::filesystem::current_path();

    AppendUniquePath(candidates, std::filesystem::absolute(cwd / "steam_input_manifest.vdf"));
    AppendUniquePath(candidates, std::filesystem::absolute(cwd / "steam_input" / "steam_input_manifest.vdf"));
    AppendUniquePath(candidates, std::filesystem::absolute(cwd / "steaminputVDF" / "steam_input_manifest.vdf"));

    return candidates;
}

bool TrySetActionManifest(ISteamInput* si,
                          const std::filesystem::path& manifestPath,
                          std::filesystem::path& loadedManifestPath) {
    if (!std::filesystem::exists(manifestPath)) {
        return false;
    }
    if (!IsSteamInputActionManifestFile(manifestPath)) {
        return false;
    }

    const std::string manifestUtf8 = WideToUtf8(manifestPath.wstring());
    if (manifestUtf8.empty() || !si->SetInputActionManifestFilePath(manifestUtf8.c_str())) {
        return false;
    }

    loadedManifestPath = manifestPath;
    return true;
}

std::optional<std::filesystem::path> GetSteamControllerConfigsRootPath(const std::filesystem::path& steamRoot) {
    char installDir[MAX_PATH] = {};
    auto* apps = SteamApps();
    if (apps) {
        const uint32 bytesCopied = apps->GetAppInstallDir(kSteamInputConfigsAppId, installDir, static_cast<uint32>(sizeof(installDir)));
        if (bytesCopied > 0 && installDir[0] != '\0') {
            std::filesystem::path configsRoot(installDir);
            std::error_code ec;
            auto absolute = std::filesystem::weakly_canonical(configsRoot, ec);
            if (!ec) {
                return absolute;
            }
            return std::filesystem::absolute(configsRoot);
        }
    }

    if (!steamRoot.empty()) {
        return steamRoot / "steamapps" / "common" / "Steam Controller Configs";
    }

    return std::nullopt;
}

void AppendVdfSource(std::vector<SteamInputVdfSource>& sources,
                     const std::filesystem::path& sourcePath,
                     const std::filesystem::path& relativePath,
                     VdfDestinationKind destinationKind) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(sourcePath, ec)) {
        return;
    }

    const auto absolute = std::filesystem::absolute(sourcePath, ec);
    const auto normalizedSource = ec ? sourcePath.lexically_normal() : absolute.lexically_normal();
    const auto duplicate = std::find_if(
        sources.begin(),
        sources.end(),
        [&](const SteamInputVdfSource& existing) {
            return existing.sourcePath.lexically_normal() == normalizedSource ||
                   (existing.destinationKind == destinationKind &&
                    existing.sourcePath.filename() == sourcePath.filename());
        });
    if (duplicate != sources.end()) {
        return;
    }

    sources.push_back({ normalizedSource, relativePath.generic_string(), destinationKind });
}

void AppendControllerVdfSources(std::vector<SteamInputVdfSource>& sources,
                                const std::filesystem::path& directory,
                                const std::filesystem::path& relativePrefix) {
    std::error_code ec;
    if (!std::filesystem::is_directory(directory, ec)) {
        return;
    }

    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
        if (ec) {
            break;
        }
        if (!entry.is_regular_file(ec)) {
            continue;
        }

        const auto filename = entry.path().filename();
        const std::string filenameUtf8 = filename.generic_string();
        if (filenameUtf8.rfind("controller_", 0) == 0 && entry.path().extension() == ".vdf") {
            AppendVdfSource(
                sources,
                entry.path(),
                relativePrefix.empty() ? filename : relativePrefix / filename,
                VdfDestinationKind::ControllerConfig);
        }
    }
}

std::vector<SteamInputVdfSource> DiscoverSteamInputVdfSources(uint32_t appId) {
    std::vector<SteamInputVdfSource> sources;
    if (appId == 0) {
        return sources;
    }

    const auto cwd = std::filesystem::current_path();
    const std::string appActionFile = "game_actions_" + std::to_string(appId) + ".vdf";
    const std::string appIdText = std::to_string(appId);
    const std::vector<std::filesystem::path> roots = {
        cwd / "steaminputVDF",
        cwd / "steam_input",
        cwd,
    };

    for (const auto& root : roots) {
        AppendVdfSource(
            sources,
            root / "controller_config" / appActionFile,
            std::filesystem::path("controller_config") / appActionFile,
            VdfDestinationKind::InGameActions);
        AppendVdfSource(
            sources,
            root / appActionFile,
            appActionFile,
            VdfDestinationKind::InGameActions);

        AppendControllerVdfSources(sources, root, {});
        AppendControllerVdfSources(sources, root / appIdText, std::filesystem::path(appIdText));
        AppendControllerVdfSources(
            sources,
            root / "config" / appIdText,
            std::filesystem::path("config") / appIdText);
    }

    return sources;
}

std::string BuildSteamInputVdfSourceSignature(const std::vector<SteamInputVdfSource>& sources) {
    std::vector<std::string> parts;
    parts.reserve(sources.size());

    for (const auto& source : sources) {
        std::error_code ec;
        const auto size = std::filesystem::file_size(source.sourcePath, ec);
        if (ec) {
            continue;
        }
        const auto writeTime = std::filesystem::last_write_time(source.sourcePath, ec);
        const auto writeTicks = ec ? 0 : writeTime.time_since_epoch().count();

        parts.push_back(
            source.relativePath.generic_string() + "|" +
            std::to_string(static_cast<unsigned long long>(size)) + "|" +
            std::to_string(static_cast<long long>(writeTicks)));
    }

    std::sort(parts.begin(), parts.end());

    std::string signature;
    for (const auto& part : parts) {
        signature += part;
        signature += ";";
    }
    return signature;
}

std::filesystem::path BuildSteamInputVdfDestination(const SteamInputVdfSource& source,
                                                    const std::filesystem::path& steamRoot,
                                                    const std::filesystem::path& configsRoot,
                                                    uint32_t appId,
                                                    uint32_t accountId) {
    if (source.destinationKind == VdfDestinationKind::InGameActions) {
        return steamRoot / "controller_config" / source.sourcePath.filename();
    }
    return configsRoot /
           std::to_string(accountId) /
           "config" /
           std::to_string(appId) /
           source.sourcePath.filename();
}

bool AreSteamInputVdfDestinationsPresent(const std::vector<SteamInputVdfSource>& sources,
                                         const std::filesystem::path& steamRoot,
                                         const std::filesystem::path& configsRoot,
                                         uint32_t appId,
                                         uint32_t accountId) {
    for (const auto& source : sources) {
        const auto destination = BuildSteamInputVdfDestination(source, steamRoot, configsRoot, appId, accountId);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(destination, ec)) {
            return false;
        }
    }
    return true;
}

bool CopySteamInputVdfSources(const std::vector<SteamInputVdfSource>& sources,
                              const std::filesystem::path& steamRoot,
                              const std::filesystem::path& configsRoot,
                              uint32_t appId,
                              uint32_t accountId) {
    for (const auto& source : sources) {
        const auto destination = BuildSteamInputVdfDestination(source, steamRoot, configsRoot, appId, accountId);
        std::error_code ec;
        std::filesystem::create_directories(destination.parent_path(), ec);
        if (ec) {
            LogToFrontend(std::string("[SteamInput] Failed to create VDF directory: ") + destination.parent_path().string(), "warn");
            return false;
        }

        std::filesystem::copy_file(
            source.sourcePath,
            destination,
            std::filesystem::copy_options::overwrite_existing,
            ec);
        if (ec) {
            LogToFrontend(std::string("[SteamInput] Failed to copy VDF file: ") + destination.string(), "warn");
            return false;
        }
    }

    return true;
}

unsigned short ClampMotorValue(float value) {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    return static_cast<unsigned short>(clamped * 65535.0f);
}
}

static constexpr int k_MaxControllers = STEAM_INPUT_MAX_COUNT;
static constexpr const char* k_CloudSettingsFile = "settings.json";

bool SteamServiceImpl::RestartIfNecessary() {
    // 返回 true 表示应用未通过 Steam 启动，需要重启，调用方应立即退出；本地调试可定义 CM_STEAM_NO_RESTART 跳过
#ifndef CM_STEAM_NO_RESTART
    if (SteamAPI_RestartAppIfNecessary(k_uAppIdInvalid)) {
        LogToFrontend("[Steam] Not launched via Steam, restarting through Steam client...", "info");
        return true;
    }
#endif
    return false;
}

bool SteamServiceImpl::Init() {
    std::lock_guard lock(m_mutex);
    if (m_available) return true;

    if (!SteamAPI_Init()) {
        LogToFrontend("[Steam] SteamAPI_Init failed — not launched via Steam or missing steam_appid.txt.", "debug");
        return false;
    }
    m_apiInited = true;

    // SDK 文档说明：成就/统计数据已在进程启动前由 Steam 客户端自动同步到本地缓存，
    // 无需额外请求。UserStatsReceived_t 在此 SDK 版本中不会自动触发，直接标记就绪。
    m_statsReady = true;

    auto* si = SteamInput();
    if (!si || !si->Init(false)) {
        LogToFrontend("[Steam] SteamInput init failed.", "warn");
        SteamAPI_Shutdown();
        m_apiInited = false;
        return false;
    }

    m_available = true;
    LogToFrontend("[Steam] Steam initialized successfully.", "info");
    RefreshControllers();
    return true;
}

bool SteamServiceImpl::EnsureSteamInputVdfInstalled() {
    std::lock_guard lock(m_mutex);
    if (!m_available) {
        return false;
    }

    auto* utils = SteamUtils();
    auto* user = SteamUser();
    const uint32_t appId = utils
        ? static_cast<uint32_t>(utils->GetAppID())
        : 0;
    const uint32_t accountId = user
        ? static_cast<uint32_t>(user->GetSteamID().GetAccountID())
        : 0;

    bool installed = false;
    try {
        const auto sources = DiscoverSteamInputVdfSources(appId);
        const auto sourceSignature = BuildSteamInputVdfSourceSignature(sources);
        auto steamRoot = GetSteamClientRootPath();

        if (appId == 0 || accountId == 0) {
            LogToFrontend("[SteamInput] Skipped VDF install: missing Steam AppID or account ID.", "warn");
        } else if (sources.empty() || sourceSignature.empty()) {
            LogToFrontend("[SteamInput] Skipped VDF install: no bundled VDF source files found.", "warn");
        } else if (!steamRoot.has_value()) {
            LogToFrontend("[SteamInput] Skipped VDF install: Steam client root was not found.", "warn");
        } else {
            auto configsRoot = GetSteamControllerConfigsRootPath(steamRoot.value());
            if (!configsRoot.has_value()) {
                LogToFrontend("[SteamInput] Skipped VDF install: Steam Controller Configs root was not found.", "warn");
            } else {
                auto& settings = SettingsManager::Get();
                const bool installStateMatches =
                    settings.steamInputVdfInstalled &&
                    settings.steamInputVdfInstalledAppId == appId &&
                    settings.steamInputVdfInstalledAccountId == accountId &&
                    settings.steamInputVdfInstallSignature == sourceSignature;
                const bool destinationsPresent = AreSteamInputVdfDestinationsPresent(
                    sources,
                    steamRoot.value(),
                    configsRoot.value(),
                    appId,
                    accountId);

                if (installStateMatches && destinationsPresent) {
                    installed = true;
                } else if (CopySteamInputVdfSources(sources, steamRoot.value(), configsRoot.value(), appId, accountId)) {
                    settings.steamInputVdfInstalled = true;
                    settings.steamInputVdfInstalledAppId = appId;
                    settings.steamInputVdfInstalledAccountId = accountId;
                    settings.steamInputVdfInstallSignature = sourceSignature;
                    settings.SaveToFile();

                    char msg[192];
                    snprintf(msg, sizeof(msg),
                        "[SteamInput] Installed %zu bundled VDF files for AppID %u.",
                        sources.size(),
                        appId);
                    LogToFrontend(msg, "info");
                    installed = true;
                }
            }
        }
    } catch (...) {
        LogToFrontend("[SteamInput] VDF install failed due to an exception.", "warn");
    }

    InitInputActions();
    RefreshControllers();
    return installed;
}

void SteamServiceImpl::InitInputActions() {
    auto* si = SteamInput();
    if (!si) return;

    std::filesystem::path loadedManifestPath;
    bool manifestSetOk = false;
    auto* utils = SteamUtils();
    const uint32_t appId = utils
        ? static_cast<uint32_t>(utils->GetAppID())
        : 0;

    try {
        const std::vector<std::filesystem::path> candidates = BuildActionManifestCandidates();
        for (const auto& path : candidates) {
            if (TrySetActionManifest(si, path, loadedManifestPath)) {
                manifestSetOk = true;
                break;
            }
        }
    } catch (...) {
        LogToFrontend("[SteamInput] Manifest probe failed due to an exception.", "warn");
    }

    if (!manifestSetOk) {
        LogToFrontend(
            "[SteamInput] No explicit action manifest override found; using Steam-provided action manifest/configuration.",
            "info");
    } else {
        LogToFrontend(std::string("[SteamInput] Action manifest loaded: ") + loadedManifestPath.string(), "info");
    }

    // 设完 manifest 后强制执行一次同步 tick 再查询句柄
    si->RunFrame();
    SteamAPI_RunCallbacks();

    m_actionSetGamepadDiag = si->GetActionSetHandle("GamepadDiagnostics");

    m_ahMove     = si->GetAnalogActionHandle("move");
    m_ahCamera   = si->GetAnalogActionHandle("camera");
    m_ahTriggerL = si->GetAnalogActionHandle("trigger_l");
    m_ahTriggerR = si->GetAnalogActionHandle("trigger_r");

    m_digitalBtns.clear();
    auto addBtn = [&](const char* name, uint32_t mask) {
        InputDigitalActionHandle_t h = si->GetDigitalActionHandle(name);
        if (h) {
            m_digitalBtns.push_back({ h, mask });
        }
    };

    // 匹配 CM_BTN 掩码
    addBtn("btn_up",     1 << 0); // CM_BTN_UP
    addBtn("btn_down",   1 << 1); // CM_BTN_DOWN
    addBtn("btn_left",   1 << 2); // CM_BTN_LEFT
    addBtn("btn_right",  1 << 3); // CM_BTN_RIGHT
    addBtn("btn_start",  1 << 4); // CM_BTN_START
    addBtn("btn_back",   1 << 5); // CM_BTN_BACK
    addBtn("btn_l3",     1 << 6); // CM_BTN_L3
    addBtn("btn_r3",     1 << 7); // CM_BTN_R3
    addBtn("btn_lb",     1 << 8); // CM_BTN_LB
    addBtn("btn_rb",     1 << 9); // CM_BTN_RB
    addBtn("btn_guide",  1 << 10);// CM_BTN_GUIDE
    addBtn("btn_touchpad", 1 << 11); // CM_BTN_TOUCHPAD
    addBtn("btn_a",      1 << 12); // CM_BTN_A
    addBtn("btn_b",      1 << 13); // CM_BTN_B
    addBtn("btn_x",      1 << 14); // CM_BTN_X
    addBtn("btn_y",      1 << 15); // CM_BTN_Y
    addBtn("btn_paddle_1", 1 << 16); // CM_BTN_PADDLE_1
    addBtn("btn_paddle_2", 1 << 17); // CM_BTN_PADDLE_2
    addBtn("btn_paddle_3", 1 << 18); // CM_BTN_PADDLE_3
    addBtn("btn_paddle_4", 1 << 19); // CM_BTN_PADDLE_4
    addBtn("btn_extra_1",  1 << 20); // CM_BTN_EXTRA_1
    addBtn("btn_extra_2",  1 << 21); // CM_BTN_EXTRA_2
    addBtn("btn_mute",     1 << 22); // CM_BTN_MUTE

    if (!m_actionSetGamepadDiag ||
        (!m_ahMove && !m_ahCamera && !m_ahTriggerL && !m_ahTriggerR) ||
        m_digitalBtns.empty()) {
        char handleWarn[512];
        snprintf(handleWarn, sizeof(handleWarn),
            "[SteamInput] Action handles incomplete: set=%llu, move=%llu, camera=%llu, trigger_l=%llu, trigger_r=%llu, digital=%zu",
            static_cast<unsigned long long>(m_actionSetGamepadDiag),
            static_cast<unsigned long long>(m_ahMove),
            static_cast<unsigned long long>(m_ahCamera),
            static_cast<unsigned long long>(m_ahTriggerL),
            static_cast<unsigned long long>(m_ahTriggerR),
            m_digitalBtns.size());
        LogToFrontend(handleWarn, "warn");
    }
}

void SteamServiceImpl::Shutdown() {
    std::lock_guard lock(m_mutex);
    m_controllers.clear();
    m_lastSessionConfig.reset();
    m_loggedFilteredHandles.clear();
    m_available = false;
    if (m_apiInited) {
        SteamAPI_Shutdown();
        m_apiInited = false;
    }
}

void SteamServiceImpl::Update() {
    if (!m_available) return;
    std::lock_guard lock(m_mutex);
    // 高频轮询线程活跃时，由轮询线程负责 RunFrame()
    if (!m_pollerActive.load()) {
        SteamInput()->RunFrame();
    }
    SteamAPI_RunCallbacks();
    RefreshControllers();
}

void SteamServiceImpl::RefreshControllers() {
    auto* si = SteamInput();
    if (!si) return;

    const uint16_t sessionConfig = si->GetSessionInputConfigurationSettings();
    if (!m_lastSessionConfig.has_value() || *m_lastSessionConfig != sessionConfig) {
        m_lastSessionConfig = sessionConfig;
        char cfgMsg[192];
        snprintf(cfgMsg, sizeof(cfgMsg),
            "[SteamInput] Session input configuration: mask=0x%04X (PS=%d Xbox=%d Generic=%d Switch=%d)",
            static_cast<unsigned int>(sessionConfig),
            (sessionConfig & k_ESteamInputConfigurationEnableType_Playstation) ? 1 : 0,
            (sessionConfig & k_ESteamInputConfigurationEnableType_Xbox) ? 1 : 0,
            (sessionConfig & k_ESteamInputConfigurationEnableType_Generic) ? 1 : 0,
            (sessionConfig & k_ESteamInputConfigurationEnableType_Switch) ? 1 : 0);
        LogToFrontend(cfgMsg, "info");
    }

    InputHandle_t handles[k_MaxControllers] = {};
    int count = si->GetConnectedControllers(handles);
    if (count < 0) count = 0;
    if (count > k_MaxControllers) count = k_MaxControllers;

    uint64_t activeFilteredHandles[k_MaxControllers] = {};
    int activeFilteredCount = 0;
    m_controllers.clear();
    m_controllers.reserve(count);
    for (int i = 0; i < count; ++i) {
        const InputHandle_t handle = handles[i];
        const auto type = si->GetInputTypeForHandle(handle);
        const uint32_t remotePlaySessionId = si->GetRemotePlaySessionID(handle);
        const char* typeName = steam_input::SteamInputTypeName(type);

        if (!steam_input::IsControllerEnabledInSession(type, sessionConfig, remotePlaySessionId)) {
            activeFilteredHandles[activeFilteredCount++] = handle;
            if (std::find(m_loggedFilteredHandles.begin(), m_loggedFilteredHandles.end(), handle) == m_loggedFilteredHandles.end()) {
                m_loggedFilteredHandles.push_back(handle);
                char skipMsg[256];
                snprintf(skipMsg, sizeof(skipMsg),
                    "[SteamInput] Ignored controller disabled in session config: handle=%llu, type=\"%s\", sessionConfig=0x%04X, requiredMask=0x%04X",
                    static_cast<unsigned long long>(handle),
                    typeName,
                    static_cast<unsigned int>(sessionConfig),
                    static_cast<unsigned int>(steam_input::RequiredSessionConfigMask(type)));
                LogToFrontend(skipMsg, "info");
            }
            continue;
        }

        SteamControllerInfo info;
        info.handle  = handle;
        info.typeId  = static_cast<int>(type);
        info.hasMotion = type == k_ESteamInputType_SteamController || type == k_ESteamInputType_SteamDeckController ||
            type == k_ESteamInputType_PS4Controller || type == k_ESteamInputType_PS5Controller ||
            type == k_ESteamInputType_SwitchProController || type == k_ESteamInputType_SwitchJoyConPair ||
            type == k_ESteamInputType_SwitchJoyConSingle;
        info.gamepadIndex = si->GetGamepadIndexForController(handle);
        info.typeName = typeName;
        m_controllers.push_back(std::move(info));
    }

    if (!m_loggedFilteredHandles.empty()) {
        std::erase_if(m_loggedFilteredHandles, [&](uint64_t loggedHandle) {
            return std::find(
                activeFilteredHandles,
                activeFilteredHandles + activeFilteredCount,
                loggedHandle) == activeFilteredHandles + activeFilteredCount;
        });
    }
}

std::vector<SteamControllerInfo> SteamServiceImpl::GetControllers() const {
    std::lock_guard lock(m_mutex);
    return m_controllers;
}

SteamControllerInfo SteamServiceImpl::FindByHandle(uint64_t handle) const {
    std::lock_guard lock(m_mutex);
    if (!handle) return {};

    for (const auto& c : m_controllers) {
        if (c.handle == handle) {
            return c;
        }
    }
    return {};
}

SteamControllerInfo SteamServiceImpl::FindByVidPid(uint16_t vid, uint16_t) const {
    std::lock_guard lock(m_mutex);

    SteamControllerInfo uniqueMatch;
    for (const auto& c : m_controllers) {
        bool match = false;
        switch (vid) {
        case 0x054C: match = (c.typeId == k_ESteamInputType_PS5Controller ||
                              c.typeId == k_ESteamInputType_PS4Controller ||
                              c.typeId == k_ESteamInputType_PS3Controller); break;
        case 0x045E: match = (c.typeId == k_ESteamInputType_XBoxOneController ||
                              c.typeId == k_ESteamInputType_XBox360Controller); break;
        case 0x057E: match = (c.typeId == k_ESteamInputType_SwitchProController ||
                              c.typeId == k_ESteamInputType_SwitchJoyConPair    ||
                              c.typeId == k_ESteamInputType_SwitchJoyConSingle); break;
        case 0x28DE: match = (c.typeId == k_ESteamInputType_SteamController ||
                              c.typeId == k_ESteamInputType_SteamDeckController); break;
        default:     match = (c.typeId == k_ESteamInputType_GenericGamepad); break;
        }
        if (!match) continue;
        if (uniqueMatch.IsValid()) return {};
        uniqueMatch = c;
    }
    return uniqueMatch;
}

// ── 运动传感器 ────────────────────────────────────────────────────────────────

SteamMotionData SteamServiceImpl::GetMotionData(uint64_t handle) const {
    if (!m_available || !handle) return {};

    auto* si = SteamInput();
    if (!si) return {};

    InputMotionData_t imd = si->GetMotionData(handle);
    SteamMotionData r;
    r.valid = true;
    r.rotQuatX = imd.rotQuatX;
    r.rotQuatY = imd.rotQuatY;
    r.rotQuatZ = imd.rotQuatZ;
    r.rotQuatW = imd.rotQuatW;
    r.posAccelX = imd.posAccelX;
    r.posAccelY = imd.posAccelY;
    r.posAccelZ = imd.posAccelZ;
    r.rotVelX = imd.rotVelX;
    r.rotVelY = imd.rotVelY;
    r.rotVelZ = imd.rotVelZ;
    return r;
}

// ── 高频轮询支持 ──────────────────────────────────────────────────────────────

std::unique_lock<std::mutex> SteamServiceImpl::LockMutex() {
    return std::unique_lock<std::mutex>(m_mutex);
}

void SteamServiceImpl::StartHighFrequencyPolling() {
    m_pollerActive.store(true);
}

void SteamServiceImpl::StopHighFrequencyPolling() {
    m_pollerActive.store(false);
}

SteamActionHandleSnapshot SteamServiceImpl::GetActionHandleSnapshot() const {
    std::lock_guard lock(m_mutex);
    SteamActionHandleSnapshot snap;
    snap.actionSet   = static_cast<uint64_t>(m_actionSetGamepadDiag);
    snap.ahMove      = static_cast<uint64_t>(m_ahMove);
    snap.ahCamera    = static_cast<uint64_t>(m_ahCamera);
    snap.ahTriggerL  = static_cast<uint64_t>(m_ahTriggerL);
    snap.ahTriggerR  = static_cast<uint64_t>(m_ahTriggerR);
    snap.digitalBtns.reserve(m_digitalBtns.size());
    for (const auto& btn : m_digitalBtns) {
        snap.digitalBtns.push_back({ static_cast<uint64_t>(btn.handle), btn.mask });
    }
    return snap;
}

SteamInputState SteamServiceImpl::GetInputState(uint64_t handle) const {
    SteamInputState state;
    if (!m_available || !handle) return state;

    if (!m_actionSetGamepadDiag) return state;

    auto* si = SteamInput();
    if (!si) return state;

    // 确保当前使用的 action set 是 GamepadDiagnostics
    if (si->GetCurrentActionSet(handle) != m_actionSetGamepadDiag) {
        si->ActivateActionSet(handle, m_actionSetGamepadDiag);
    }

    state.valid = true;

    // 读取模拟摇杆
    InputAnalogActionData_t move = si->GetAnalogActionData(handle, m_ahMove);
    if (move.bActive) {
        state.lx = move.x;
        state.ly = -move.y; // 反转 Y 轴，适配前端逻辑
    }

    InputAnalogActionData_t camera = si->GetAnalogActionData(handle, m_ahCamera);
    if (camera.bActive) {
        state.rx = camera.x;
        state.ry = -camera.y; // 反转 Y 轴，适配前端逻辑
    }

    // 读取模拟扳机
    InputAnalogActionData_t tl = si->GetAnalogActionData(handle, m_ahTriggerL);
    if (tl.bActive) {
        state.triggerL = tl.x;
    }

    InputAnalogActionData_t tr = si->GetAnalogActionData(handle, m_ahTriggerR);
    if (tr.bActive) {
        state.triggerR = tr.x;
    }

    // 读取数字按钮
    for (const auto& btn : m_digitalBtns) {
        InputDigitalActionData_t d = si->GetDigitalActionData(handle, btn.handle);
        if (d.bActive && d.bState) {
            state.buttons |= btn.mask;
        }
    }

    return state;
}

// ── 成就 ──────────────────────────────────────────────────────────────────────

void SteamServiceImpl::UnlockAchievement(const char* apiName) {
    if (!m_available) {
        LogToFrontend(std::string("[Steam] Cannot unlock ") + apiName + ": Steam not available.", "warn");
        return;
    }
    if (!m_statsReady) {
        m_pendingAchievements.emplace_back(apiName);
        LogToFrontend(std::string("[Steam] Achievement queued until stats are ready: ") + apiName, "info");
        return;
    }
    auto* stats = SteamUserStats();
    if (!stats) return;
    stats->SetAchievement(apiName);
    const bool stored = stats->StoreStats();
    LogToFrontend(std::string("[Steam] Achievement unlocked: ") + apiName, "info");
    if (!stored) {
        LogToFrontend(std::string("[Steam] StoreStats() failed for ") + apiName, "warn");
    }
}

bool SteamServiceImpl::IsAchievementUnlocked(const char* apiName) const {
    if (!m_available || !m_statsReady) return false;
    auto* stats = SteamUserStats();
    if (!stats) return false;
    bool achieved = false;
    stats->GetAchievement(apiName, &achieved);
    return achieved;
}

// ── Steam 回调 ──────────────────────────────────────────────────────────

void SteamServiceImpl::OnUserStatsReceived(UserStatsReceived_t* pCallback) {
    if (!m_available) return;
    if (pCallback->m_eResult == k_EResultOK) {
        m_statsReady = true;
        for (int i = 0; i < k_nAchievementCount; ++i) {
            SteamUserStats()->GetAchievement(g_Achievements[i].m_pchAchievementID,
                &g_Achievements[i].m_bAchieved);
        }
        if (!m_pendingAchievements.empty()) {
            for (const auto& name : m_pendingAchievements) {
                SteamUserStats()->SetAchievement(name.c_str());
                LogToFrontend(std::string("[Steam] Achievement unlocked: ") + name, "info");
            }
            m_pendingAchievements.clear();
            SteamUserStats()->StoreStats();
        }
    }
}

void SteamServiceImpl::OnUserStatsStored(UserStatsStored_t* pCallback) {
    if (!m_available) return;
    const AppId_t appId = SteamUtils() ? SteamUtils()->GetAppID() : 0;
    if (pCallback->m_nGameID != appId) return;

    if (pCallback->m_eResult != k_EResultOK) {
        char buf[128];
        snprintf(buf, sizeof(buf), "[Steam] Stats store failed: %d", pCallback->m_eResult);
        LogToFrontend(buf, "warn");
    }
}

uint64_t SteamServiceImpl::GetSteamId64() const {
    if (!m_available) return 0;
    auto* user = SteamUser();
    if (!user) return 0;
    return user->GetSteamID().ConvertToUint64();
}

// ── 云存档 ────────────────────────────────────────────────────────────────────

bool SteamServiceImpl::SaveSettingsToCloud(const std::string& json) {
    if (!m_available) return false;
    auto* storage = SteamRemoteStorage();
    if (!storage) return false;
    return storage->FileWrite(k_CloudSettingsFile, json.c_str(), (int32)json.size());
}

bool SteamServiceImpl::LoadSettingsFromCloud(std::string& outJson) {
    if (!m_available) return false;
    auto* storage = SteamRemoteStorage();
    if (!storage || !storage->FileExists(k_CloudSettingsFile)) return false;
    int32 size = storage->GetFileSize(k_CloudSettingsFile);
    if (size <= 0) return false;
    outJson.resize(size);
    int32 read = storage->FileRead(k_CloudSettingsFile, outJson.data(), size);
    if (read != size) { outJson.clear(); return false; }
    return true;
}

bool SteamServiceImpl::IsDlcOwned(uint32_t appId) const {
    if (!m_available) return false;
    auto* apps = SteamApps();
    return apps && apps->BIsDlcInstalled((AppId_t)appId);
}

void SteamServiceImpl::ActivateOverlay(const char* dialog) {
    if (!m_available) return;
    auto* friends = SteamFriends();
    if (friends) friends->ActivateGameOverlay(dialog);
}

void SteamServiceImpl::ActivateOverlayUrl(const char* url) {
    if (!m_available) return;
    auto* friends = SteamFriends();
    if (friends) friends->ActivateGameOverlayToWebPage(url);
}

void SteamServiceImpl::SetVibration(uint64_t handle,
                                    float left,
                                    float right,
                                    float leftTrigger,
                                    float rightTrigger) {
    if (!m_available || !handle) return;
    auto* si = SteamInput();
    if (si) {
        const unsigned short leftSpeed = ClampMotorValue(left);
        const unsigned short rightSpeed = ClampMotorValue(right);
        const unsigned short leftTriggerSpeed = ClampMotorValue(leftTrigger);
        const unsigned short rightTriggerSpeed = ClampMotorValue(rightTrigger);

        // 仅在句柄切换时记录首条震动诊断日志
        static uint64_t s_lastLoggedHandle = 0;
        if (handle != s_lastLoggedHandle) {
            s_lastLoggedHandle = handle;
            char msg[256];
            snprintf(msg, sizeof(msg),
                "[SteamInput] SetVibration called: handle=0x%llX, L=%u R=%u LT=%u RT=%u",
                (unsigned long long)handle, leftSpeed, rightSpeed,
                leftTriggerSpeed, rightTriggerSpeed);
            LogToFrontend(msg, "info");
        }

        si->TriggerVibration(handle, leftSpeed, rightSpeed);
        si->TriggerVibrationExtended(
            handle,
            leftSpeed,
            rightSpeed,
            leftTriggerSpeed,
            rightTriggerSpeed);
    }
}

void SteamServiceImpl::SetLEDColor(uint64_t handle, uint8_t r, uint8_t g, uint8_t b) {
    if (!m_available || !handle) return;
    auto* si = SteamInput();
    if (si) {
        si->SetLEDColor(handle, r, g, b, k_ESteamInputLEDFlag_SetColor);
    }
}

#endif // CM_STEAM_BUILD
