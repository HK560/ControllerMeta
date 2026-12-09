// ControllerMeta.cpp - WinMain 入口点与 WebView2 宿主

#ifndef UNICODE
#define UNICODE
#endif

#define NOMINMAX
#include <Windows.h>
#include <shlwapi.h>
#pragma comment(lib, "Shlwapi.lib")
#include <mmsystem.h>
#pragma comment(lib, "Winmm.lib")   // timeBeginPeriod / timeEndPeriod
#include <shlobj.h>
#include <shellapi.h>
#include <wrl.h>
#include <string>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <algorithm>
#include <iterator>
#include <limits>
#include <vector>
#include <cwctype>
#include <commdlg.h>
#pragma comment(lib, "Comdlg32.lib")
#include <commctrl.h>
#pragma comment(lib, "Comctl32.lib")
#include <urlmon.h>
#pragma comment(lib, "Urlmon.lib")
// 启用 ComCtl32 v6 以确保 TaskDialogIndirect 原生任务对话框可用
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

#include <dwmapi.h>
#pragma comment(lib, "Dwmapi.lib")
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include "Utils.h"
#include "AppHost.h"
#include "BuildInfo.h"
#include "CrashReporter.h"
#include "DataPipeline.h"
#include "DesktopOverlayWindowManager.h"
#include "DeviceDatabase.h"
#include "GameInputHelper.h"
#include "GamepadManager.h"
#include "HidMonitorService.h"
#include "ISteamService.h"
#include "IpcRouter.h"
#include "Logger.h"
#include "OverlayServer.h"
#include "SettingsManager.h"
#include "UpdateChecker.h"
#include "UpdateInstaller.h"
#include "tools/ToolWindowManager.h"
#include "resource.h"

#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"

using namespace rapidjson;

using namespace Microsoft::WRL;


#ifdef CM_STEAM_BUILD
#include "protocols/SteamInputDataProvider.h"
bool g_steamInputDataMode = false;     // 是否使用 SteamInput 数据覆盖原生 HID 数据
#endif

// LogToFrontend 的前向声明（实现在全局变量之后，以便可以使用 g_webview）
void LogToFrontend(const std::string& msg, const std::string& level);


// 全局变量
DWORD g_mainThreadId = 0;
HWND g_hwnd = nullptr;
ComPtr<ICoreWebView2Controller> g_webviewController;
ComPtr<ICoreWebView2> g_webview;
ComPtr<ICoreWebView2Environment> g_webviewEnvironment;

void PostJsonSafe(const std::string& json) {
    if (json.empty()) return;
    if (g_mainThreadId != 0 && GetCurrentThreadId() == g_mainThreadId) {
        AppHost::Get().PostJson(json);
    } else if (g_hwnd) {
        auto pStr = new std::string(json);
        if (!PostMessage(g_hwnd, WM_APP + 50, 0, reinterpret_cast<LPARAM>(pStr))) {
            delete pStr;
        }
    }
}
GamepadManager g_gamepadManager;
// GameInput 替代 XInputRumble 的所有功能（设备发现除外）
const UINT_PTR TIMER_ID_FLUSH = 1;
const UINT_PTR TIMER_ID_WEBVIEW_INIT_TIMEOUT = 2;
const UINT TIMER_INTERVAL_MS = 8; // ~125fps data push
constexpr UINT kWebViewInitTimeoutMs = 15000; // WebView2 初始化超时阈值（15 秒）
// 当前刷新间隔；可由 set_push_interval IPC 消息动态修改。
UINT g_currentTimerIntervalMs = TIMER_INTERVAL_MS;
// WinMM 1ms 定时器精度是否已激活（sub-8ms 推送时启用）。
bool g_highResTimerActive = false;
bool g_webViewReady = false;
bool g_webViewRecoveryDialogShown = false;
OverlayServer g_overlayServer;
DesktopOverlayWindowManager g_desktopOverlayWindowManager;

constexpr UINT WM_TRAYICON = WM_APP + 100;
constexpr UINT TRAY_ICON_ID = 1;
constexpr UINT ID_TRAY_SHOW = 40001;
constexpr UINT ID_TRAY_EXIT = 40002;
constexpr wchar_t kSingleInstanceMutexName[] = L"Local\\ControllerMeta.SingleInstance";
constexpr wchar_t kActivateInstanceMessageName[] = L"ControllerMeta.ActivateExistingInstance";
constexpr int kDefaultOverlayPort = 24560;

struct AppInstanceConfig {
    bool isDefaultInstance = true;
    std::wstring instanceId = L"default";
    std::wstring appDataDir;
    std::wstring webView2UserDataDir;
    std::wstring frontendAssetsDir;
    std::wstring mutexName = kSingleInstanceMutexName;
    std::wstring windowClassName = L"ControllerMeta";
    std::wstring windowTitle = L"ControllerMeta";
};

struct LaunchParameters {
    std::wstring instanceId = L"default";
    std::wstring cleanupAppDataDir;
    DWORD cleanupWaitPid = 0;

    bool IsCleanupMode() const {
        return !cleanupAppDataDir.empty();
    }
};

struct StorageScope {
    bool steamBuild = false;
    uint64_t steamId64 = 0;
};

UINT g_taskbarCreatedMessage = 0;
UINT g_activateInstanceMessage = 0;
bool g_trayIconVisible = false;
bool g_windowHiddenToTray = false;
bool g_exitRequestedFromTray = false;
HANDLE g_singleInstanceMutex = nullptr;
AppInstanceConfig g_instanceConfig;


// 前向声明
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
bool InitWebView2(HWND hwnd);
void HandleWebView2StartupTimeout(HWND hwnd);
void OnWebViewReady();
void HandleWebMessage(const std::wstring& message);
void SetHighResTimer(bool enable);
bool AddTrayIcon(HWND hwnd);
void RemoveTrayIcon(HWND hwnd);
bool MinimizeWindowToTray(HWND hwnd);
void RestoreWindowFromTray(HWND hwnd);
void ShowTrayContextMenu(HWND hwnd);
void RequestAppExit();
void RequestClearCurrentInstanceAppDataAndExit();
HWND FindExistingMainWindow(DWORD timeoutMs);

// 启动期致命错误统一入口：按系统语言选择文案，标题与图标保持一致。
int ShowFatalError(HWND owner, UINT buttons, const wchar_t* zhText, const wchar_t* enText) {
    const bool chinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
    return MessageBoxW(owner,
        chinese ? zhText : enText,
        chinese ? L"ControllerMeta - 致命错误" : L"ControllerMeta - Fatal Error",
        MB_ICONERROR | buttons);
}

// FormatMessageW 的文案常带尾部换行，去掉以免提示框里出现多余空行。
std::wstring GetSystemErrorMessage(DWORD errorCode) {
    wchar_t buffer[512] = {};
    if (errorCode == ERROR_SUCCESS) return {};
    if (FormatMessageW(
            FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr,
            errorCode,
            0,
            buffer,
            static_cast<DWORD>(std::size(buffer)),
            nullptr) == 0) {
        return {};
    }

    std::wstring message(buffer);
    while (!message.empty() && (message.back() == L'\r' || message.back() == L'\n')) {
        message.pop_back();
    }
    return message;
}

void ShowStartupDirectoryError(const std::wstring& label, const std::wstring& path, DWORD errorCode) {
    const std::wstring systemMessage = GetSystemErrorMessage(errorCode);

    std::wstring zhMessage = L"程序无法初始化存储目录，界面将不会启动。\n\n目录类型：" + label +
        L"\n目录：" + path + L"\n错误码：" + std::to_wstring(errorCode);
    if (!systemMessage.empty()) zhMessage += L"\n系统信息：" + systemMessage;
    zhMessage += L"\n\n请检查目录权限、磁盘可用空间，以及安全软件是否拦截了写入。";

    std::wstring enMessage = L"ControllerMeta could not initialize its storage directory. The UI cannot start.\n\nDirectory: " +
        label + L"\nPath: " + path + L"\nError: " + std::to_wstring(errorCode);
    if (!systemMessage.empty()) enMessage += L"\nSystem message: " + systemMessage;
    enMessage += L"\n\nCheck directory permissions, free disk space, and security software write blocking.";

    ShowFatalError(nullptr, MB_OK, zhMessage.c_str(), enMessage.c_str());
}

std::wstring GetLocalAppDataRoot() {
    wchar_t localAppData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData))) {
        return localAppData;
    }
    return L"";
}

std::wstring SanitizeInstanceId(const std::wstring& rawInstanceId) {
    std::wstring sanitized;
    sanitized.reserve(rawInstanceId.size());

    for (wchar_t ch : rawInstanceId) {
        const wchar_t lowered = static_cast<wchar_t>(std::towlower(ch));
        if ((lowered >= L'a' && lowered <= L'z') ||
            (lowered >= L'0' && lowered <= L'9') ||
            lowered == L'.' || lowered == L'_' || lowered == L'-') {
            sanitized.push_back(lowered);
        } else if (!std::iswspace(ch)) {
            sanitized.push_back(L'_');
        }
    }

    while (!sanitized.empty() && (sanitized.front() == L'.' || sanitized.front() == L'_' || sanitized.front() == L'-')) {
        sanitized.erase(sanitized.begin());
    }
    while (!sanitized.empty() && (sanitized.back() == L'.' || sanitized.back() == L'_' || sanitized.back() == L'-')) {
        sanitized.pop_back();
    }

    if (sanitized.empty()) {
        return L"default";
    }
    return sanitized;
}

bool TryParseUint32(const std::wstring& rawValue, DWORD& outValue) {
    try {
        const unsigned long parsedValue = std::stoul(rawValue);
        if (parsedValue > MAXDWORD) {
            return false;
        }

        outValue = static_cast<DWORD>(parsedValue);
        return true;
    } catch (...) {
        return false;
    }
}

LaunchParameters ParseLaunchParametersFromCommandLine() {
    constexpr wchar_t kInstancePrefix[] = L"--instance=";
    constexpr size_t kInstancePrefixLength = (sizeof(kInstancePrefix) / sizeof(kInstancePrefix[0])) - 1;
    constexpr wchar_t kCleanupPrefix[] = L"--cleanup-appdata=";
    constexpr size_t kCleanupPrefixLength = (sizeof(kCleanupPrefix) / sizeof(kCleanupPrefix[0])) - 1;
    constexpr wchar_t kWaitPidPrefix[] = L"--wait-pid=";
    constexpr size_t kWaitPidPrefixLength = (sizeof(kWaitPidPrefix) / sizeof(kWaitPidPrefix[0])) - 1;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return {};
    }

    LaunchParameters parameters;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--instance" && i + 1 < argc) {
            parameters.instanceId = argv[++i];
            continue;
        }

        if (arg.rfind(kInstancePrefix, 0) == 0 && arg.size() > kInstancePrefixLength) {
            parameters.instanceId = arg.substr(kInstancePrefixLength);
            continue;
        }

        if (arg == L"--cleanup-appdata" && i + 1 < argc) {
            parameters.cleanupAppDataDir = argv[++i];
            continue;
        }

        if (arg.rfind(kCleanupPrefix, 0) == 0 && arg.size() > kCleanupPrefixLength) {
            parameters.cleanupAppDataDir = arg.substr(kCleanupPrefixLength);
            continue;
        }

        if (arg == L"--wait-pid" && i + 1 < argc) {
            DWORD waitPid = 0;
            if (TryParseUint32(argv[++i], waitPid)) {
                parameters.cleanupWaitPid = waitPid;
            }
            continue;
        }

        if (arg.rfind(kWaitPidPrefix, 0) == 0 && arg.size() > kWaitPidPrefixLength) {
            DWORD waitPid = 0;
            if (TryParseUint32(arg.substr(kWaitPidPrefixLength), waitPid)) {
                parameters.cleanupWaitPid = waitPid;
            }
        }
    }

    LocalFree(argv);
    parameters.instanceId = SanitizeInstanceId(parameters.instanceId);
    return parameters;
}

uint32_t ComputeInstanceHash(const std::wstring& instanceId) {
    uint32_t hash = 2166136261u;
    for (wchar_t ch : instanceId) {
        hash ^= static_cast<uint32_t>(std::towlower(ch));
        hash *= 16777619u;
    }
    return hash;
}

int ComputeDefaultOverlayPort(const std::wstring& instanceId) {
    if (instanceId == L"default") {
        return kDefaultOverlayPort;
    }
    return kDefaultOverlayPort + 1 + static_cast<int>(ComputeInstanceHash(instanceId) % 1000u);
}

std::wstring SanitizePathComponent(const std::wstring& value) {
    std::wstring sanitized;
    sanitized.reserve(value.size());

    for (wchar_t ch : value) {
        if ((ch >= L'a' && ch <= L'z') ||
            (ch >= L'A' && ch <= L'Z') ||
            (ch >= L'0' && ch <= L'9') ||
            ch == L'.' || ch == L'_' || ch == L'-') {
            sanitized.push_back(ch);
        } else {
            sanitized.push_back(L'_');
        }
    }

    return sanitized;
}

std::wstring BuildFrontendAssetsVersionTag() {
    return SanitizePathComponent(Utf8ToWide(APP_VERSION_STR)) + L"_" +
           SanitizePathComponent(Utf8ToWide(BUILD_TIMESTAMP_STR));
}

AppInstanceConfig BuildInstanceConfig(const std::wstring& instanceId, const StorageScope& storageScope) {
    AppInstanceConfig config;
    config.instanceId = instanceId;
    config.isDefaultInstance = (instanceId == L"default");

    const std::wstring localAppDataRoot = GetLocalAppDataRoot();
    std::wstring baseAppDataDir;
    std::wstring runtimeSuffix;

    if (storageScope.steamBuild) {
        if (storageScope.steamId64 != 0) {
            const std::wstring steamUserId = std::to_wstring(storageScope.steamId64);
            baseAppDataDir = localAppDataRoot + L"\\ControllerMetaSteam\\users\\" + steamUserId;
            runtimeSuffix = L".steam." + steamUserId;
        } else {
            baseAppDataDir = localAppDataRoot + L"\\ControllerMetaSteam\\offline";
            runtimeSuffix = L".steam.offline";
        }
    } else {
        baseAppDataDir = localAppDataRoot + L"\\ControllerMeta";
    }

    if (config.isDefaultInstance) {
        config.appDataDir = baseAppDataDir;
        if (!runtimeSuffix.empty()) {
            config.mutexName += runtimeSuffix;
            config.windowClassName += runtimeSuffix;
            config.windowTitle = L"ControllerMeta [Steam]";
        }
    } else {
        config.appDataDir = baseAppDataDir + L"\\instances\\" + instanceId;
        config.mutexName = std::wstring(kSingleInstanceMutexName) + runtimeSuffix + L"." + instanceId;
        config.windowClassName = L"ControllerMeta" + runtimeSuffix + L"." + instanceId;
        config.windowTitle = storageScope.steamBuild
            ? L"ControllerMeta [Steam " + instanceId + L"]"
            : L"ControllerMeta [" + instanceId + L"]";
    }

    config.webView2UserDataDir = config.appDataDir + L"\\WebView2Data";
    config.frontendAssetsDir = config.appDataDir + L"\\frontend\\" + BuildFrontendAssetsVersionTag();
    return config;
}

struct InitialMainWindowPlacement {
    RECT rect = {};
    bool restored = false;
    bool maximized = false;
};

bool ValidateAndClampMainWindowRect(RECT& rect) {
    int width = rect.right - rect.left;
    int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return false;
    }

    HMONITOR monitor = MonitorFromRect(&rect, MONITOR_DEFAULTTONULL);
    if (!monitor) {
        return false;
    }

    MONITORINFO monitorInfo = {};
    monitorInfo.cbSize = sizeof(monitorInfo);
    if (!GetMonitorInfoW(monitor, &monitorInfo)) {
        return false;
    }

    const RECT& workArea = monitorInfo.rcWork;
    const int workWidth = workArea.right - workArea.left;
    const int workHeight = workArea.bottom - workArea.top;
    width = std::min(width, workWidth);
    height = std::min(height, workHeight);

    rect.right = rect.left + width;
    rect.bottom = rect.top + height;

    if (rect.left < workArea.left) {
        OffsetRect(&rect, workArea.left - rect.left, 0);
    }
    if (rect.top < workArea.top) {
        OffsetRect(&rect, 0, workArea.top - rect.top);
    }
    if (rect.right > workArea.right) {
        OffsetRect(&rect, workArea.right - rect.right, 0);
    }
    if (rect.bottom > workArea.bottom) {
        OffsetRect(&rect, 0, workArea.bottom - rect.bottom);
    }

    return rect.right > rect.left && rect.bottom > rect.top;
}

InitialMainWindowPlacement ResolveInitialMainWindowPlacement(int defaultWidth, int defaultHeight) {
    InitialMainWindowPlacement placement;
    placement.rect = { 0, 0, defaultWidth, defaultHeight };

    const MainWindowPlacementSettings& saved = SettingsManager::Get().mainWindowPlacement;
    if (!saved.valid) {
        return placement;
    }
    if (saved.width <= 0 || saved.height <= 0 ||
        saved.x > std::numeric_limits<LONG>::max() - saved.width ||
        saved.y > std::numeric_limits<LONG>::max() - saved.height) {
        return placement;
    }

    RECT savedRect = {
        saved.x,
        saved.y,
        saved.x + saved.width,
        saved.y + saved.height
    };
    if (!ValidateAndClampMainWindowRect(savedRect)) {
        return placement;
    }

    placement.rect = savedRect;
    placement.restored = true;
    placement.maximized = saved.maximized;
    return placement;
}

void CaptureMainWindowPlacement(HWND hwnd) {
    WINDOWPLACEMENT placement = {};
    placement.length = sizeof(placement);
    if (!GetWindowPlacement(hwnd, &placement)) {
        return;
    }

    const RECT& rect = placement.rcNormalPosition;
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return;
    }

    MainWindowPlacementSettings& saved = SettingsManager::Get().mainWindowPlacement;
    saved.valid = true;
    saved.x = rect.left;
    saved.y = rect.top;
    saved.width = width;
    saved.height = height;
    saved.maximized = placement.showCmd == SW_SHOWMAXIMIZED;
}

void SaveMainWindowPlacement(HWND hwnd) {
    CaptureMainWindowPlacement(hwnd);
    SettingsManager::Get().SaveToFile();
}

std::wstring NormalizePathForComparison(const std::filesystem::path& path) {
    std::wstring normalized = path.lexically_normal().native();
    std::replace(normalized.begin(), normalized.end(), L'/', L'\\');

    while (normalized.size() > 3 && !normalized.empty() && normalized.back() == L'\\') {
        normalized.pop_back();
    }

    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return normalized;
}

bool IsSameOrChildPath(const std::wstring& targetPath, const std::wstring& rootPath) {
    if (targetPath == rootPath) {
        return true;
    }

    return targetPath.size() > rootPath.size() &&
           targetPath.compare(0, rootPath.size(), rootPath) == 0 &&
           targetPath[rootPath.size()] == L'\\';
}

std::wstring GetInstanceMarkerPath(const std::filesystem::path& appDataDir) {
    return (appDataDir / L".cm-instance").wstring();
}

bool WriteInstanceMarker(const std::wstring& appDataDir, const std::wstring& instanceId) {
    std::ofstream out(std::filesystem::path(GetInstanceMarkerPath(appDataDir)),
        std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    // 实例 ID 已由 SanitizeInstanceId 限制为 ASCII 安全字符，可直接写入 UTF-8 文件。
    std::string marker;
    marker.reserve(instanceId.size());
    for (const wchar_t ch : instanceId) {
        marker.push_back(static_cast<char>(ch));
    }
    out.write(marker.data(), static_cast<std::streamsize>(marker.size()));
    return out.good();
}

bool ReadInstanceMarker(const std::filesystem::path& appDataDir, std::wstring& instanceId) {
    std::ifstream in(std::filesystem::path(GetInstanceMarkerPath(appDataDir)), std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    const std::string raw((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
    const size_t first = raw.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return false;
    }
    const size_t last = raw.find_last_not_of(" \t\r\n");
    instanceId = Utf8ToWide(raw.substr(first, last - first + 1));
    return !instanceId.empty();
}

bool IsStrictChildPath(const std::wstring& candidate, const std::wstring& root) {
    return candidate != root && IsSameOrChildPath(candidate, root);
}

bool PathContainsInstancesSegment(const std::filesystem::path& targetDir,
                                  const std::filesystem::path& root) {
    const std::wstring targetValue = NormalizePathForComparison(targetDir);
    const std::wstring rootValue = NormalizePathForComparison(root);
    if (!IsStrictChildPath(targetValue, rootValue)) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path relative = std::filesystem::relative(targetDir, root, ec);
    if (ec) {
        return true;
    }
    for (const auto& part : relative) {
        if (_wcsicmp(part.c_str(), L"instances") == 0) {
            return true;
        }
    }
    return false;
}

// 清理目标必须同时满足：
//   1. 最终路径位于本机 AppData 的 ControllerMeta / ControllerMetaSteam 之下；
//   2. 路径形态精确匹配当前实例（默认实例或 <base>\instances\<id>）；
//   3. 目录内存在与实例 ID 一致的 .cm-instance 所有权标记。
// 默认实例清理时保留 instances 子树，避免误删其他实例的数据。
bool IsAllowedCleanupTarget(const std::filesystem::path& targetDir,
                            const std::wstring& instanceId,
                            bool& preserveInstances) {
    preserveInstances = (instanceId == L"default");
    if (targetDir.empty() || instanceId.empty()) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path canonicalTarget =
        std::filesystem::weakly_canonical(targetDir, ec);
    if (ec) {
        return false;
    }

    const std::filesystem::path localAppData(GetLocalAppDataRoot());
    if (localAppData.empty()) {
        return false;
    }

    const std::filesystem::path normalRoot = localAppData / L"ControllerMeta";
    const std::filesystem::path steamRoot = localAppData / L"ControllerMetaSteam";

    const std::wstring targetValue = NormalizePathForComparison(canonicalTarget);
    const std::wstring normalValue = NormalizePathForComparison(normalRoot);
    const std::wstring steamValue = NormalizePathForComparison(steamRoot);

    const bool underNormal = IsSameOrChildPath(targetValue, normalValue);
    const bool underSteam = IsSameOrChildPath(targetValue, steamValue);
    if (!underNormal && !underSteam) {
        return false;
    }
    // Steam 根目录本身不是任何实例的数据目录。
    if (targetValue == steamValue) {
        return false;
    }
    // 普通布局的根目录只允许默认实例清理。
    if (targetValue == normalValue && !preserveInstances) {
        return false;
    }

    if (preserveInstances) {
        if (PathContainsInstancesSegment(canonicalTarget, normalRoot) ||
            PathContainsInstancesSegment(canonicalTarget, steamRoot)) {
            return false;
        }
    } else {
        const std::wstring expectedParent = L"instances";
        if (_wcsicmp(canonicalTarget.filename().c_str(), instanceId.c_str()) != 0) {
            return false;
        }
        if (_wcsicmp(canonicalTarget.parent_path().filename().c_str(), expectedParent.c_str()) != 0) {
            return false;
        }
    }

    // 所有权凭据：启动时写入的标记必须与命令行声明的实例一致。
    std::wstring markerInstanceId;
    if (!ReadInstanceMarker(canonicalTarget, markerInstanceId)) {
        return false;
    }
    if (_wcsicmp(markerInstanceId.c_str(), instanceId.c_str()) != 0) {
        return false;
    }

    return true;
}

std::wstring GetExecutablePath() {
    wchar_t modulePath[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return L"";
    }

    return std::wstring(modulePath, length);
}

std::wstring QuoteCommandLineArgument(const std::wstring& value) {
    std::wstring quoted;
    quoted.reserve(value.size() + 2);
    quoted.push_back(L'"');
    for (wchar_t ch : value) {
        if (ch == L'"') {
            quoted.push_back(L'\\');
        }
        quoted.push_back(ch);
    }
    quoted.push_back(L'"');
    return quoted;
}

bool DeleteInstanceDataWithRetries(const std::filesystem::path& targetDir,
                                   bool preserveInstances) {
    constexpr int kMaxAttempts = 80;
    constexpr DWORD kRetryDelayMs = 250;

    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        std::error_code ec;
        if (!std::filesystem::exists(targetDir, ec)) {
            return true;
        }
        if (ec) {
            Sleep(kRetryDelayMs);
            continue;
        }

        bool pending = false;
        std::filesystem::directory_iterator iterator(targetDir, ec);
        if (ec) {
            pending = true;
        } else {
            for (const auto& entry : iterator) {
                if (preserveInstances &&
                    _wcsicmp(entry.path().filename().c_str(), L"instances") == 0) {
                    continue;
                }

                std::error_code removeError;
                std::filesystem::remove_all(entry.path(), removeError);
                std::error_code existsError;
                if (std::filesystem::exists(entry.path(), existsError)) {
                    pending = true;
                }
            }
        }

        if (!pending && !preserveInstances) {
            std::error_code removeError;
            std::filesystem::remove_all(targetDir, removeError);
            std::error_code existsError;
            if (!std::filesystem::exists(targetDir, existsError)) {
                return true;
            }
            pending = true;
        }

        if (!pending) {
            return true;
        }
        Sleep(kRetryDelayMs);
    }

    std::error_code ec;
    if (preserveInstances) {
        // 只剩 instances 子树（或空目录）即视为清理成功。
        for (const auto& entry : std::filesystem::directory_iterator(targetDir, ec)) {
            if (ec) {
                return false;
            }
            if (_wcsicmp(entry.path().filename().c_str(), L"instances") != 0) {
                return false;
            }
        }
        return true;
    }

    return !std::filesystem::exists(targetDir, ec);
}

int RunCleanupMode(const LaunchParameters& parameters) {
    const std::filesystem::path targetDir(parameters.cleanupAppDataDir);
    bool preserveInstances = false;
    if (!IsAllowedCleanupTarget(targetDir, parameters.instanceId, preserveInstances)) {
        return 2;
    }

    if (parameters.cleanupWaitPid != 0) {
        HANDLE parentProcess = OpenProcess(SYNCHRONIZE, FALSE, parameters.cleanupWaitPid);
        if (parentProcess) {
            WaitForSingleObject(parentProcess, 30000);
            CloseHandle(parentProcess);
        } else {
            Sleep(1500);
        }
    }

    Sleep(500);
    return DeleteInstanceDataWithRetries(targetDir, preserveInstances) ? 0 : 1;
}

bool LaunchCleanupHelperProcess(const std::wstring& targetDir,
                                const std::wstring& instanceId) {
    const std::filesystem::path cleanupTarget(targetDir);
    bool preserveInstances = false;
    if (!IsAllowedCleanupTarget(cleanupTarget, instanceId, preserveInstances)) {
        return false;
    }

    const std::wstring executablePath = GetExecutablePath();
    if (executablePath.empty()) {
        return false;
    }

    const std::wstring commandLine =
        QuoteCommandLineArgument(executablePath) +
        L" --cleanup-appdata " + QuoteCommandLineArgument(cleanupTarget.native()) +
        L" --instance " + QuoteCommandLineArgument(instanceId) +
        L" --wait-pid " + std::to_wstring(GetCurrentProcessId());

    std::vector<wchar_t> mutableCommandLine(commandLine.begin(), commandLine.end());
    mutableCommandLine.push_back(L'\0');

    STARTUPINFOW startupInfo{};
    startupInfo.cb = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo{};

    const BOOL created = CreateProcessW(
        executablePath.c_str(),
        mutableCommandLine.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &startupInfo,
        &processInfo);

    if (!created) {
        return false;
    }

    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);
    return true;
}

bool AddTrayIcon(HWND hwnd) {
    if (g_trayIconVisible) return true;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = TRAY_ICON_ID;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP_ICON));
    if (!nid.hIcon) {
        nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    }
    wcsncpy_s(nid.szTip, g_instanceConfig.windowTitle.c_str(), _TRUNCATE);

    if (!Shell_NotifyIconW(NIM_ADD, &nid)) {
        return false;
    }

    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
    g_trayIconVisible = true;
    return true;
}

void RemoveTrayIcon(HWND hwnd) {
    if (!g_trayIconVisible) return;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = TRAY_ICON_ID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayIconVisible = false;
}

bool MinimizeWindowToTray(HWND hwnd) {
    if (!SettingsManager::Get().minimizeToTrayEnabled) return false;

    if (!AddTrayIcon(hwnd)) {
        return false;
    }

    ShowWindow(hwnd, SW_HIDE);
    AppHost::Get().SetWindowActive(false);
    g_windowHiddenToTray = true;
    return true;
}

void RestoreWindowFromTray(HWND hwnd) {
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
    AppHost::Get().SetWindowActive(true);
    g_windowHiddenToTray = false;
    RemoveTrayIcon(hwnd);
}

void ShowTrayContextMenu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    const std::wstring showLabel = L"Show " + g_instanceConfig.windowTitle;
    AppendMenuW(menu, MF_STRING, ID_TRAY_SHOW, showLabel.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(
        menu,
        TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN,
        pt.x,
        pt.y,
        0,
        hwnd,
        nullptr
    );

    DestroyMenu(menu);
    PostMessageW(hwnd, WM_NULL, 0, 0);
}

void RequestAppExit() {
    g_exitRequestedFromTray = true;
    if (g_hwnd && IsWindow(g_hwnd)) {
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    } else {
        PostQuitMessage(0);
    }
}

void RequestClearCurrentInstanceAppDataAndExit() {
    const std::wstring appDataDir = SettingsManager::Get().GetAppDataDir();
    if (appDataDir.empty()) {
        RequestAppExit();
        return;
    }

    if (!LaunchCleanupHelperProcess(appDataDir, g_instanceConfig.instanceId)) {
        LogToFrontend("[System] Failed to launch app-data cleanup helper. A normal exit will continue, but cleanup may be incomplete.", "warn");
    }

    RequestAppExit();
}

HWND FindExistingMainWindow(DWORD timeoutMs) {
    const DWORD startTick = GetTickCount();
    while (true) {
        HWND existing = FindWindowW(g_instanceConfig.windowClassName.c_str(), nullptr);
        if (existing != nullptr) {
            return existing;
        }

        if (GetTickCount() - startTick >= timeoutMs) {
            return nullptr;
        }

        Sleep(50);
    }
}


// 程序入口
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    int crashArgc = 0;
    LPWSTR* crashArgv = CommandLineToArgvW(GetCommandLineW(), &crashArgc);
    if (crashArgv) {
        const auto crashHandlerResult = CrashReporter::TryRunHandlerMode(crashArgc, crashArgv);
        LocalFree(crashArgv);
        if (crashHandlerResult) {
            return *crashHandlerResult;
        }
    }

    int updateInstallerExitCode = 0;
    if (TryRunUpdateInstallerMode(updateInstallerExitCode)) {
        return updateInstallerExitCode;
    }

    g_mainThreadId = GetCurrentThreadId();
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const LaunchParameters launchParameters = ParseLaunchParametersFromCommandLine();
    if (launchParameters.IsCleanupMode()) {
        return RunCleanupMode(launchParameters);
    }

    // 初始化 Winsock（OverlayServer HTTP/SSE 服务器所需）
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);

    // 将当前工作目录设置为 EXE 目录，以便使用相对路径
    SetCurrentDirectoryW(GetExeDirectory().c_str());

    // 在创建窗口或存储路径前先完成 Steam 启动检查与初始化；非 Steam 构建中这些调用为 no-op。
    if (SteamService().RestartIfNecessary()) {
        return 0;
    }
    SteamService().Init();

    StorageScope storageScope;
    storageScope.steamBuild = SteamService().IsSteamBuild();
    storageScope.steamId64 = SteamService().GetSteamId64();

    g_instanceConfig = BuildInstanceConfig(launchParameters.instanceId, storageScope);

    // 尽早完成单实例互斥锁检查，避免同实例二次启动在退出前并发写入日志/marker 或拉起崩溃助手。
    g_activateInstanceMessage = RegisterWindowMessageW(kActivateInstanceMessageName);
    g_singleInstanceMutex = CreateMutexW(nullptr, FALSE, g_instanceConfig.mutexName.c_str());
    if (!g_singleInstanceMutex) {
        return 1;
    }

    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindExistingMainWindow(2000);
        if (existing && g_activateInstanceMessage != 0) {
            DWORD_PTR ignored = 0;
            SendMessageTimeoutW(
                existing,
                g_activateInstanceMessage,
                0,
                0,
                SMTO_ABORTIFHUNG | SMTO_NORMAL,
                3000,
                &ignored);
        }
        CloseHandle(g_singleInstanceMutex);
        g_singleInstanceMutex = nullptr;
        return 0;
    }

    // 准备 AppData 与前端资源目录。这里必须返回错误码而不是抛异常：filesystem 抛出的
    // 异常在日志和窗口初始化前无人捕获，会让程序无日志、无提示地直接终止。
    DWORD directoryError = ERROR_SUCCESS;
    if (!EnsureDirectoryExists(g_instanceConfig.appDataDir, directoryError)) {
        ShowStartupDirectoryError(L"AppData", g_instanceConfig.appDataDir, directoryError);
        return 1;
    }

    const bool crashReporterReady = CrashReporter::Initialize(g_instanceConfig.appDataDir);

    // 尽早初始化文件日志，确保后续启动日志都能写入磁盘
    AppHost::Get().InitFileLogger(g_instanceConfig.appDataDir);

    // 写入实例所有权标记：后续清理助手只允许删除标记与实例 ID 匹配的目录。
    if (!WriteInstanceMarker(g_instanceConfig.appDataDir, g_instanceConfig.instanceId)) {
        LogToFrontend("[System] Failed to write the instance marker; automatic app-data cleanup will refuse to run.", "warn");
    }
    if (!EnsureDirectoryExists(g_instanceConfig.frontendAssetsDir, directoryError)) {
        LogToFrontend("[System] Failed to initialize frontend asset directory. Win32 error: "
            + std::to_string(directoryError), "error");
        ShowStartupDirectoryError(L"Frontend assets", g_instanceConfig.frontendAssetsDir, directoryError);
        return 1;
    }
    if (!crashReporterReady) {
        LogToFrontend("[CrashReporter] Failed to initialize crash dump collection.", "warn");
    }
    const auto crashReports = CrashReporter::ConsumePendingReports(g_instanceConfig.appDataDir);
    if (crashReports.count > 0) {
        const int utf8Length = WideCharToMultiByte(
            CP_UTF8, 0, crashReports.newestPath.data(),
            static_cast<int>(crashReports.newestPath.size()), nullptr, 0, nullptr, nullptr);
        std::string newestDumpPath(static_cast<size_t>(std::max(utf8Length, 0)), '\0');
        if (utf8Length > 0) {
            WideCharToMultiByte(
                CP_UTF8, 0, crashReports.newestPath.data(),
                static_cast<int>(crashReports.newestPath.size()), newestDumpPath.data(),
                utf8Length, nullptr, nullptr);
        }
        LogToFrontend(
            "[CrashReporter] Found " + std::to_string(crashReports.count)
                + " crash dump(s) from a previous run. Newest: " + newestDumpPath,
            "warn");
    }

    SettingsManager::Get().SetAppDataDir(g_instanceConfig.appDataDir);
    SettingsManager::Get().overlayPort = ComputeDefaultOverlayPort(g_instanceConfig.instanceId);

    // 尽早加载配置，确保设备初始化时即可读取陀螺仪零偏等数据
    SettingsManager::Get().LoadFromFile();

    // 配置加载后安装随包 Steam Input VDF，以便读取并记录安装完成状态
    SteamService().EnsureSteamInputVdfInstalled();

    DataPipeline::Get().Initialize(&g_gamepadManager, &g_overlayServer);
    g_gamepadManager.SetUnifiedDeviceRecognitionEnabled(
        SettingsManager::Get().unifiedDeviceRecognitionEnabled);
    HidMonitorService::Get().Initialize(&g_gamepadManager);

    SteamService().Update();  // 失败静默，非阻塞；非 Steam 构建为 no-op

    if (!EnsureEmbeddedFrontendAssets(g_instanceConfig.frontendAssetsDir)) {
        LogToFrontend("[System] Failed to extract embedded frontend assets.", "error");
        ShowFatalError(nullptr, MB_OK,
            L"释放内嵌前端资源失败，程序无法加载界面。",
            L"Failed to extract embedded frontend assets. The UI cannot be loaded.");
        return 1;
    }
    CleanupStaleFrontendAssets(
        std::filesystem::path(g_instanceConfig.frontendAssetsDir).parent_path().wstring(),
        g_instanceConfig.frontendAssetsDir);
    g_overlayServer.SetStaticRoot(g_instanceConfig.frontendAssetsDir);
    g_desktopOverlayWindowManager.Initialize(
        hInstance,
        g_instanceConfig.webView2UserDataDir,
        &g_overlayServer);

    // 初始化设备数据库
    g_deviceDatabase.Initialize(g_instanceConfig.appDataDir);

    // 初始化 COM
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // 初始化 GameInput
    if (!g_gameInputHelper.Initialize()) {
        LogToFrontend("[Backend] Failed to initialize GameInput!", "error");
    }

    // 创建一个与主题匹配的画刷
    const bool isDarkInitialTheme = SettingsManager::Get().IsDarkTheme();
    HBRUSH hBackBrush = CreateSolidBrush(isDarkInitialTheme ? RGB(15, 17, 23) : RGB(248, 250, 252));

    // 注册窗口类
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APP_ICON));
    wc.hIconSm = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APP_ICON));
    wc.hbrBackground = hBackBrush; // 关键：预置原生窗口背景画刷，避免首帧白黑闪烁
    wc.lpszClassName = g_instanceConfig.windowClassName.c_str();
    RegisterClassExW(&wc);


    // 按主显示器 DPI 缩放初始窗口尺寸，使窗口在任意系统缩放下都以预期逻辑尺寸显示。
    // 使用 GetDC(NULL) + LOGPIXELSX，仅依赖 <Windows.h>，无需额外 SDK 头文件。
    const HDC hScreenDC = GetDC(nullptr);
    const int dpiX      = GetDeviceCaps(hScreenDC, LOGPIXELSX);
    ReleaseDC(nullptr, hScreenDC);
    const float dpiScale = dpiX / 96.0f;
    const int clientW = static_cast<int>(1330 * dpiScale);
    const int clientH = static_cast<int>(890  * dpiScale);

    // 自动补齐边框与标题栏差额，使 WebView2 客户区（网页视口）在 100% 缩放下精确为 1330x890
    RECT clientRect = { 0, 0, clientW, clientH };
    using PFN_AdjustWindowRectExForDpi = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static auto pfnAdjustForDpi = reinterpret_cast<PFN_AdjustWindowRectExForDpi>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
    if (pfnAdjustForDpi && dpiX > 0) {
        pfnAdjustForDpi(&clientRect, WS_OVERLAPPEDWINDOW, FALSE, 0, dpiX);
    } else {
        AdjustWindowRectEx(&clientRect, WS_OVERLAPPEDWINDOW, FALSE, 0);
    }
    const int initW = clientRect.right - clientRect.left;
    const int initH = clientRect.bottom - clientRect.top;
    const InitialMainWindowPlacement initialPlacement = ResolveInitialMainWindowPlacement(initW, initH);
    const int initX = initialPlacement.restored ? initialPlacement.rect.left : CW_USEDEFAULT;
    const int initY = initialPlacement.restored ? initialPlacement.rect.top : CW_USEDEFAULT;
    const int windowW = initialPlacement.restored ? (initialPlacement.rect.right - initialPlacement.rect.left) : initW;
    const int windowH = initialPlacement.restored ? (initialPlacement.rect.bottom - initialPlacement.rect.top) : initH;

    // 创建窗口（此时尚未调用 ShowWindow，待主题与 DWM 属性应用后再显示）
    g_hwnd = CreateWindowExW(
        0, g_instanceConfig.windowClassName.c_str(), g_instanceConfig.windowTitle.c_str(),
        WS_OVERLAPPEDWINDOW,
        initX, initY, windowW, windowH,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!g_hwnd) return 1;

    // 关键：在 ShowWindow 之前应用 DWM 沉浸式暗色模式属性，防止系统标题栏首帧出现白黑白闪烁
    BOOL useDarkMode = isDarkInitialTheme ? TRUE : FALSE;
    DwmSetWindowAttribute(g_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDarkMode, sizeof(useDarkMode));

    AppHost::Get().SetUiDispatcher(g_hwnd, g_mainThreadId);

    g_taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");

    // 背景画刷 (hbrBackground) 与 DWM 属性已前置生效，防止白黑跳变。
    const bool launchRequestsMinimized =
        nCmdShow == SW_SHOWMINIMIZED || nCmdShow == SW_MINIMIZE || nCmdShow == SW_SHOWMINNOACTIVE;
    const int initialShowCommand =
        initialPlacement.restored && initialPlacement.maximized && !launchRequestsMinimized
            ? SW_MAXIMIZE
            : nCmdShow;
    ShowWindow(g_hwnd, initialShowCommand);
    UpdateWindow(g_hwnd);

    // 注册原始输入；设备枚举和初始化由后台 MonitorThread 串行执行。
    g_gamepadManager.Register(g_hwnd);
    g_gamepadManager.StartMonitor(g_hwnd);


    // 初始化 WebView2；目录准备失败时 InitWebView2 已弹出提示并请求退出，须跳过后续界面初始化，
    // 否则会留下无界面的空窗口并继续跑刷新定时器。
    if (InitWebView2(g_hwnd)) {
        g_desktopOverlayWindowManager.RestoreFromSettings();

        // 注意：OverlayServer 不在此处启动。前端启动时会通过 IPC 发送
        // "set_overlay_server" 以传递用户保存的偏好设置。

        // 启动数据刷新定时器 (8ms ≈ 125fps)
        // 必须先持有 1ms 计时精度，否则 Windows 会把 8ms 的 SetTimer 抬到系统节拍（约 15.6ms）。
        SetHighResTimer(true);
        SetTimer(g_hwnd, TIMER_ID_FLUSH, TIMER_INTERVAL_MS, nullptr);

        SteamService().UnlockAchievement("ACH_CTR_FIRSTRUN");
    }

    // 消息循环：驱动整个 Win32 UI 线程和 WebView2 的回调分发。
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    DataPipeline::Get().StopAllVibration();
    g_gamepadManager.StopMonitor();
    KillTimer(g_hwnd, TIMER_ID_FLUSH);
    KillTimer(g_hwnd, TIMER_ID_WEBVIEW_INIT_TIMEOUT);
    SetHighResTimer(false);  // 确保退出时释放 WinMM 1ms 定时器精度
    ToolWindowManager::Get().Shutdown();
    g_desktopOverlayWindowManager.Shutdown();
    g_overlayServer.Stop();
    HidMonitorService::Get().Shutdown();

    SteamService().Shutdown();
    g_gameInputHelper.Shutdown();
    AppHost::Get().ShutdownFileLogger();

    CoUninitialize();
    WSACleanup();
    if (g_singleInstanceMutex) {
        CloseHandle(g_singleInstanceMutex);
        g_singleInstanceMutex = nullptr;
    }
    CrashReporter::Shutdown();
    return (int)msg.wParam;
}

// 窗口过程
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_taskbarCreatedMessage != 0 && msg == g_taskbarCreatedMessage) {
        if (g_windowHiddenToTray) {
            AddTrayIcon(hwnd);
        }
        return 0;
    }

    if (g_activateInstanceMessage != 0 && msg == g_activateInstanceMessage) {
        if (g_windowHiddenToTray) {
            RestoreWindowFromTray(hwnd);
        } else {
            ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
            SetForegroundWindow(hwnd);
            AppHost::Get().SetWindowActive(true);
        }
        return 0;
    }

    switch (msg) {
    case WM_INPUT: {
        // 处理手柄原始输入。Raw Input 消息包含一个手柄在极短时间内产生的一个或多个报告。
        const bool activeInputDevice = g_gamepadManager.ProcessInput(lParam);
        if (activeInputDevice && DataPipeline::Get().IsRealtimePush() && (AppHost::Get().IsWindowActive() || SettingsManager::Get().backgroundPushEnabled) && g_webview && AppHost::Get().IsFrontendReady()) {
            // 实时模式：绕过 8ms 定时器控制，一旦收到输入报文立即推送到前端。
            // 为了防止 8000Hz 等超高回报率设备导致 WebView2 渲染循环过载，我们将推送频率硬限制在最高 8000Hz (125µs 间隔)。
            static LARGE_INTEGER s_lastRtPush = {};
            static LARGE_INTEGER s_rtFreq = {};
            if (s_rtFreq.QuadPart == 0) QueryPerformanceFrequency(&s_rtFreq);

            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            double deltaMs = (double)(now.QuadPart - s_lastRtPush.QuadPart) * 1000.0 / s_rtFreq.QuadPart;
            if (deltaMs >= 0.125) { // 8000Hz
                DataPipeline::Get().FlushGamepadData();
                DataPipeline::Get().FlushIMUData();
                s_lastRtPush = now;
            }
        }
        // 对于 GetRawInputBuffer 模式，必须调用 DefWindowProc 来释放内核生成的 HRAWINPUT 资源。
        return DefWindowProc(hwnd, WM_INPUT, wParam, lParam);
    }

    case WM_INPUT_DEVICE_CHANGE:
        if (wParam == GIDC_REMOVAL) {
            g_gamepadManager.RemoveDevice((HANDLE)lParam);
            DataPipeline::Get().PushDeviceListToFrontend();
        }
        else if (wParam == GIDC_ARRIVAL) {
            // 设备发现入队到 MonitorThread 执行，不在 UI 线程阻塞初始化驱动
            g_gamepadManager.ProcessArrival((HANDLE)lParam);
        }
        return 0;

    case 0x0219: // WM_DEVICECHANGE
        // 0x0007 为 DBT_DEVNODES_CHANGED
        if (wParam == 0x0007) {
            LogToFrontend("[System] Hardware change detected, scheduling HID reconciliation...", "debug");
            g_gamepadManager.RequestHidReconcile();
        }
        return 0;

    case WM_TIMER:
        if (wParam == TIMER_ID_FLUSH) {
            SteamService().Update();
            DataPipeline::Get().FlushGamepadData();
            DataPipeline::Get().FlushIMUData();
            DataPipeline::Get().FlushRumbleDiagnostics();
            DataPipeline::Get().FlushGameInputRecovery();
        } else if (wParam == TIMER_ID_WEBVIEW_INIT_TIMEOUT) {
            KillTimer(hwnd, TIMER_ID_WEBVIEW_INIT_TIMEOUT);
            if (!g_webViewReady && !g_webViewRecoveryDialogShown) {
                LogToFrontend("[System] WebView2 initialization timed out.", "error");
                HandleWebView2StartupTimeout(hwnd);
            }
        }
        return 0;

    case WM_APP + 2:
        DataPipeline::Get().PushDeviceListToFrontend();
        return 0;

    case WM_APP + 3:
        HidMonitorService::Get().FlushPendingUiMessages();
        return 0;

    case WM_APP + 4:
        g_gamepadManager.RequestHidReconcile();
        return 0;

    case WM_GETMINMAXINFO:
    {
        // 按当前显示器 DPI 缩放最小窗口尺寸，使逻辑最小值在不同缩放设置下保持一致
        const UINT dpi = GetDpiForWindow(hwnd);
        const float s  = dpi / 96.0f;
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize.x = static_cast<LONG>(900 * s);
        mmi->ptMinTrackSize.y = static_cast<LONG>(700 * s);
        return 0;
    }

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED && SettingsManager::Get().minimizeToTrayEnabled) {
            if (MinimizeWindowToTray(hwnd)) {
                return 0;
            }
        }
        if (g_webviewController) {
            RECT bounds;
            GetClientRect(hwnd, &bounds);
            g_webviewController->put_Bounds(bounds);
        }
        return 0;

    case WM_CLOSE:
        SaveMainWindowPlacement(hwnd);
        if (SettingsManager::Get().minimizeToTrayEnabled && !g_exitRequestedFromTray) {
            if (MinimizeWindowToTray(hwnd)) {
                return 0;
            }
        }
        return DefWindowProc(hwnd, msg, wParam, lParam);

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_TRAY_SHOW:
            RestoreWindowFromTray(hwnd);
            return 0;
        case ID_TRAY_EXIT:
            RequestAppExit();
            return 0;
        default:
            break;
        }
        return DefWindowProc(hwnd, msg, wParam, lParam);

    case WM_TRAYICON: {
        const UINT eventCode = LOWORD(lParam);
        switch (eventCode) {
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
            RestoreWindowFromTray(hwnd);
            return 0;
        case WM_CONTEXTMENU:
        case WM_RBUTTONUP:
            ShowTrayContextMenu(hwnd);
            return 0;
        default:
            return 0;
        }
    }

    case WM_DPICHANGED: {
        // 按 Windows 在 lParam 中建议的新 Rect 调整窗口位置与尺寸以维持逻辑大小；
        // WebView2 子窗口会自动更新光栅化比例，随后由 WM_SIZE 重新贴合边界。
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(hwnd, nullptr,
            suggested->left, suggested->top,
            suggested->right  - suggested->left,
            suggested->bottom - suggested->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }

    case WM_DESTROY:
        SaveMainWindowPlacement(hwnd);
        RemoveTrayIcon(hwnd);
        AppHost::Get().SetFrontendReady(false);
        PostQuitMessage(0);
        return 0;

    case WM_ACTIVATE:
        // 跟踪窗口焦点状态，便于 FlushGamepadData() 在后台且未启用后台推送时跳过传输
        AppHost::Get().SetWindowActive(LOWORD(wParam) != WA_INACTIVE);
        return 0;

    case WM_APP + 1: {
        // 工作线程的更新检测结果回传主线程
        std::unique_ptr<UpdateCheckResult> r(reinterpret_cast<UpdateCheckResult*>(lParam));
        SetUpdateCheckInProgress(false);
        if (!r->error.empty()) {
            LogToFrontend("[Update] Check failed: " + r->error, "warn");
            PostUpdateResult("error", {}, r->error);
        } else if (r->hasUpdate) {
            LogToFrontend("[Update] New version available: " + r->info.latestVersion, "info");
            PostUpdateResult("available", r->info);
        } else {
            LogToFrontend(
                "[Update] Already up to date (local=" + std::string(APP_VERSION_STR) +
                ", remote=" + r->info.latestVersion + ")",
                "debug");
            PostUpdateResult("up_to_date");
        }
        return 0;
    }

    case WM_APP + 50: {
        std::unique_ptr<std::string> jsonStr(reinterpret_cast<std::string*>(lParam));
        if (jsonStr && !jsonStr->empty()) {
            PostJson(*jsonStr);
        }
        return 0;
    }

    case ToolWindowManager::kUiCallbackMessage: {
        ToolWindowManager::Get().DrainUiCallbacks();
        return 0;
    }

    default:
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
}

// WebView2 运行库诊断与原生修复引导
namespace {

constexpr wchar_t kWebView2BootstrapperUrl[] = L"https://go.microsoft.com/fwlink/p/?LinkId=2124703";
constexpr wchar_t kWebView2DownloadPageUrl[] = L"https://developer.microsoft.com/microsoft-edge/webview2/";

constexpr int kWebViewRecoveryBtnAutoInstall = 1001;
constexpr int kWebViewRecoveryBtnOpenDownload = 1002;
constexpr int kWebViewRecoveryBtnOpenAppsSettings = 1003;
constexpr int kWebViewRecoveryBtnResetCache = 1004;

enum class WebView2FailureKind {
    NotInstalled,
    EnvironmentFailed,
    ControllerFailed,
    InitTimeout,
    ProcessFailed,
};

bool IsChineseUiLanguage() {
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
}

std::wstring FormatHresultHex(HRESULT hr) {
    wchar_t buf[32] = {};
    swprintf_s(buf, L"0x%08X", static_cast<unsigned int>(hr));
    return buf;
}

// 启动前探测本机已安装的 WebView2 Runtime 版本；未安装或注册表损坏时返回空字符串。
std::wstring DetectInstalledWebView2Version() {
    LPWSTR versionRaw = nullptr;
    const HRESULT hr = GetAvailableCoreWebView2BrowserVersionString(nullptr, &versionRaw);
    if (FAILED(hr) || !versionRaw) {
        return L"";
    }
    std::wstring version(versionRaw);
    CoTaskMemFree(versionRaw);
    return version;
}

std::wstring DescribeWebView2FailureStage(WebView2FailureKind kind, bool chinese) {
    switch (kind) {
    case WebView2FailureKind::NotInstalled:
        return chinese ? L"运行库未安装或注册表信息缺失" : L"Runtime not installed or registry missing";
    case WebView2FailureKind::EnvironmentFailed:
        return chinese ? L"创建 WebView2 运行环境失败" : L"Failed to create WebView2 environment";
    case WebView2FailureKind::ControllerFailed:
        return chinese ? L"创建 WebView2 视图控制器失败" : L"Failed to create WebView2 controller";
    case WebView2FailureKind::InitTimeout:
        return chinese ? L"WebView2 初始化超时（15 秒无响应）" : L"WebView2 initialization timed out (15s)";
    case WebView2FailureKind::ProcessFailed:
        return chinese ? L"WebView2 浏览器核心进程意外退出" : L"WebView2 browser process exited unexpectedly";
    default:
        return chinese ? L"未知错误" : L"Unknown error";
    }
}

void OpenWebView2DownloadPage() {
    ShellExecuteW(nullptr, L"open", kWebView2DownloadPageUrl, nullptr, nullptr, SW_SHOWNORMAL);
}

// 下载微软官方 Evergreen Bootstrapper 到临时目录并启动，支持全新安装与覆盖修复；
// 若网络下载或启动失败，自动回退到打开微软官方下载页面。
void DownloadAndLaunchWebView2Bootstrapper(HWND owner, bool chinese) {
    wchar_t tempDir[MAX_PATH] = {};
    const DWORD tempLen = GetTempPathW(static_cast<DWORD>(std::size(tempDir)), tempDir);
    if (tempLen == 0 || tempLen >= std::size(tempDir)) {
        OpenWebView2DownloadPage();
        return;
    }

    const std::wstring installerPath = std::wstring(tempDir) + L"ControllerMeta_MicrosoftEdgeWebview2Setup.exe";
    const HCURSOR prevCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    const HRESULT downloadHr = URLDownloadToFileW(
        nullptr,
        kWebView2BootstrapperUrl,
        installerPath.c_str(),
        0,
        nullptr);
    SetCursor(prevCursor);

    if (FAILED(downloadHr)) {
        const std::wstring zhMsg =
            L"自动下载 WebView2 官方安装器失败（错误码：" + FormatHresultHex(downloadHr) +
            L"）。\n\n已为您打开微软官方下载页面，请手动下载“常青独立安装程序 (Evergreen Standalone Installer)”或引导程序并安装。";
        const std::wstring enMsg =
            L"Failed to download the official WebView2 installer automatically (Error: " + FormatHresultHex(downloadHr) +
            L").\n\nThe official Microsoft download page has been opened. Please download and install the Evergreen Bootstrapper or Standalone Installer manually.";
        OpenWebView2DownloadPage();
        MessageBoxW(
            owner,
            chinese ? zhMsg.c_str() : enMsg.c_str(),
            chinese ? L"ControllerMeta - 下载失败" : L"ControllerMeta - Download Failed",
            MB_ICONWARNING | MB_OK);
        return;
    }

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.hwnd = owner;
    sei.lpVerb = L"open";
    sei.lpFile = installerPath.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        const DWORD launchErr = GetLastError();
        const std::wstring zhMsg =
            L"已下载安装器但未能启动（系统错误码：" + std::to_wstring(launchErr) +
            L"）。\n\n安装器位置：" + installerPath + L"\n\n您也可以通过刚打开的官方页面手动下载安装。";
        const std::wstring enMsg =
            L"Downloaded the installer but failed to launch it (Error: " + std::to_wstring(launchErr) +
            L").\n\nInstaller path: " + installerPath + L"\n\nYou can also download it manually from the opened Microsoft page.";
        OpenWebView2DownloadPage();
        MessageBoxW(
            owner,
            chinese ? zhMsg.c_str() : enMsg.c_str(),
            chinese ? L"ControllerMeta - 启动安装器失败" : L"ControllerMeta - Launch Failed",
            MB_ICONWARNING | MB_OK);
        return;
    }

    const wchar_t* zhInfo =
        L"已启动 Microsoft Edge WebView2 官方安装/修复程序。\n\n请等待安装完成后，重新打开 ControllerMeta。";
    const wchar_t* enInfo =
        L"The official Microsoft Edge WebView2 installer/repair tool has been launched.\n\nPlease wait for it to finish, then relaunch ControllerMeta.";
    MessageBoxW(
        owner,
        chinese ? zhInfo : enInfo,
        L"ControllerMeta",
        MB_ICONINFORMATION | MB_OK);
}

// 仅清理 WebView2 浏览器数据目录，不触碰 settings.json 与用户配置文件。
void ResetWebView2CacheWithFeedback(HWND owner, bool chinese) {
    // 尽量先释放当前进程持有的 WebView2 COM 对象，减少文件占用冲突。
    g_webview.Reset();
    g_webviewController.Reset();

    const std::wstring& cacheDir = g_instanceConfig.webView2UserDataDir;
    std::error_code ec;
    const bool existed = std::filesystem::exists(cacheDir, ec);
    if (existed) {
        std::filesystem::remove_all(cacheDir, ec);
    }

    if (!ec) {
        const wchar_t* zhOk =
            L"已清理 WebView2 界面缓存（您的设置与配置文件未受影响）。\n\n请重新启动 ControllerMeta。";
        const wchar_t* enOk =
            L"WebView2 UI cache has been cleared (your settings and profiles were not affected).\n\nPlease relaunch ControllerMeta.";
        MessageBoxW(
            owner,
            chinese ? zhOk : enOk,
            L"ControllerMeta",
            MB_ICONINFORMATION | MB_OK);
    } else {
        const std::wstring zhFail =
            L"清理缓存时部分文件可能仍被占用。\n\n缓存目录：" + cacheDir +
            L"\n\n请关闭残留的 msedgewebview2.exe 进程或重启电脑后，手动删除该目录再重新打开本软件。";
        const std::wstring enFail =
            L"Some cache files could not be removed because they are still in use.\n\nCache folder: " + cacheDir +
            L"\n\nPlease end any lingering msedgewebview2.exe processes (or reboot), delete that folder manually, and relaunch the app.";
        MessageBoxW(
            owner,
            chinese ? zhFail.c_str() : enFail.c_str(),
            chinese ? L"ControllerMeta - 清理未完全成功" : L"ControllerMeta - Cache Reset Incomplete",
            MB_ICONWARNING | MB_OK);
    }
}

void ShowWebView2RecoveryDialog(
    HWND hwnd,
    WebView2FailureKind kind,
    HRESULT hr,
    const std::wstring& installedVersion) {
    if (g_webViewRecoveryDialogShown) {
        return;
    }
    g_webViewRecoveryDialogShown = true;

    if (hwnd) {
        KillTimer(hwnd, TIMER_ID_WEBVIEW_INIT_TIMEOUT);
        // 界面未成功渲染前先隐藏空白主窗口，避免对话框背后露出空白窗口。
        if (!g_webViewReady) {
            ShowWindow(hwnd, SW_HIDE);
        }
    }

    const bool chinese = IsChineseUiLanguage();
    const bool notInstalled = (kind == WebView2FailureKind::NotInstalled) || installedVersion.empty();
    const std::wstring hrHex = FormatHresultHex(hr);
    const std::wstring sysMsg = (hr != S_OK) ? GetSystemErrorMessage(static_cast<DWORD>(hr)) : L"";

    const std::wstring windowTitle = chinese
        ? L"ControllerMeta - WebView2 运行库异常"
        : L"ControllerMeta - WebView2 Runtime Issue";

    std::wstring mainInstruction;
    std::wstring content;
    if (notInstalled) {
        mainInstruction = chinese
            ? L"未检测到 Microsoft Edge WebView2 运行库"
            : L"Microsoft Edge WebView2 Runtime Not Found";
        content = chinese
            ? L"ControllerMeta 需要 Microsoft Edge WebView2 运行库来显示界面。您的系统当前未安装该组件或注册表信息已缺失，因此无法加载主界面。\n\n请选择以下方式安装后重新启动软件："
            : L"ControllerMeta requires the Microsoft Edge WebView2 Runtime to render its UI. It is not installed or its registration is missing on this PC.\n\nChoose an option below to install it, then relaunch the app:";
    } else if (kind == WebView2FailureKind::InitTimeout) {
        mainInstruction = chinese
            ? L"WebView2 界面初始化超时"
            : L"WebView2 UI Initialization Timed Out";
        content = chinese
            ? L"已检测到 WebView2 运行库，但界面内核在 15 秒内未响应。这通常是运行库文件损坏、界面缓存异常或被安全软件拦截所致。\n\n建议尝试以下修复方式："
            : L"WebView2 Runtime was detected, but the UI engine did not respond within 15 seconds. This is usually caused by a corrupted runtime, damaged UI cache, or security software blocking msedgewebview2.exe.\n\nTry one of the recovery options below:";
    } else if (kind == WebView2FailureKind::ProcessFailed) {
        mainInstruction = chinese
            ? L"WebView2 界面进程意外崩溃"
            : L"WebView2 UI Process Crashed";
        content = chinese
            ? L"WebView2 渲染核心异常退出，主界面已无法继续显示。这可能是运行库损坏、显卡驱动异常或界面缓存损坏所致。\n\n建议尝试修复运行库或重置界面缓存："
            : L"The WebView2 browser core exited unexpectedly and the UI can no longer be displayed. This may be due to a corrupted runtime, GPU driver issue, or damaged UI cache.\n\nTry repairing the runtime or resetting the UI cache:";
    } else {
        mainInstruction = chinese
            ? L"无法启动 Microsoft Edge WebView2 运行库"
            : L"Failed to Start Microsoft Edge WebView2 Runtime";
        content = chinese
            ? L"已检测到 WebView2 运行库，但初始化失败。这通常是运行库文件损坏、界面缓存异常、权限不足或被安全软件拦截所致。\n\n建议尝试以下修复方式："
            : L"WebView2 Runtime was detected, but initialization failed. This is commonly caused by a corrupted runtime, damaged cache, insufficient permissions, or security software interception.\n\nTry one of the recovery options below:";
    }

    std::wstring expandedInfo = chinese
        ? (L"故障阶段：" + DescribeWebView2FailureStage(kind, true) +
           L"\n错误代码：" + hrHex +
           (sysMsg.empty() ? L"" : (L" (" + sysMsg + L")")) +
           L"\n检测到的 WebView2 版本：" + (installedVersion.empty() ? L"未检测到" : installedVersion) +
           L"\n界面缓存目录：" + g_instanceConfig.webView2UserDataDir)
        : (L"Stage: " + DescribeWebView2FailureStage(kind, false) +
           L"\nHRESULT: " + hrHex +
           (sysMsg.empty() ? L"" : (L" (" + sysMsg + L")")) +
           L"\nDetected WebView2 version: " + (installedVersion.empty() ? L"Not detected" : installedVersion) +
           L"\nUI cache folder: " + g_instanceConfig.webView2UserDataDir);

    const std::wstring btnAutoText = notInstalled
        ? (chinese
            ? L"自动下载并安装 WebView2 运行库（推荐）\n下载微软官方在线安装器并启动，安装完成后重启本软件即可。"
            : L"Download and install WebView2 Runtime automatically (Recommended)\nDownloads and launches Microsoft's official Evergreen Bootstrapper.")
        : (chinese
            ? L"自动下载并修复 WebView2 运行库（推荐）\n运行微软官方安装器对损坏的 WebView2 运行库进行覆盖修复。"
            : L"Download and repair WebView2 Runtime automatically (Recommended)\nRuns Microsoft's official installer to repair a damaged runtime.");

    const std::wstring btnManualText = chinese
        ? L"打开微软官方下载页面\n在默认浏览器中手动下载并安装 Microsoft Edge WebView2 Runtime。"
        : L"Open Microsoft official download page\nManually download Microsoft Edge WebView2 Runtime in your browser.";

    const std::wstring btnAppsSettingsText = chinese
        ? L"打开 Windows“应用和功能”进行修复\n在系统列表中找到 Microsoft Edge WebView2 Runtime → 修改 → 修复。"
        : L"Open Windows Installed Apps to repair\nFind Microsoft Edge WebView2 Runtime -> Modify -> Repair.";

    const std::wstring btnResetCacheText = chinese
        ? L"重置 WebView2 界面缓存并退出\n仅清理浏览器运行缓存，不会删除您的手柄设置与配置文件。"
        : L"Reset WebView2 UI cache and exit\nClears browser cache only; your settings and profiles are preserved.";

    std::vector<TASKDIALOG_BUTTON> buttons;
    buttons.push_back({ kWebViewRecoveryBtnAutoInstall, btnAutoText.c_str() });
    buttons.push_back({ kWebViewRecoveryBtnOpenDownload, btnManualText.c_str() });
    if (!notInstalled) {
        buttons.push_back({ kWebViewRecoveryBtnOpenAppsSettings, btnAppsSettingsText.c_str() });
        buttons.push_back({ kWebViewRecoveryBtnResetCache, btnResetCacheText.c_str() });
    }

    TASKDIALOGCONFIG config = {};
    config.cbSize = sizeof(config);
    config.hwndParent = nullptr;
    config.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_EXPAND_FOOTER_AREA;
    config.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    config.pszWindowTitle = windowTitle.c_str();
    config.pszMainIcon = TD_ERROR_ICON;
    config.pszMainInstruction = mainInstruction.c_str();
    config.pszContent = content.c_str();
    config.cButtons = static_cast<UINT>(buttons.size());
    config.pButtons = buttons.data();
    config.nDefaultButton = kWebViewRecoveryBtnAutoInstall;
    config.pszExpandedInformation = expandedInfo.c_str();
    config.pszExpandedControlText = chinese ? L"隐藏详情" : L"Hide details";
    config.pszCollapsedControlText = chinese ? L"查看详情" : L"Show details";

    int selectedButton = 0;
    const HRESULT dialogHr = TaskDialogIndirect(&config, &selectedButton, nullptr, nullptr);
    if (FAILED(dialogHr)) {
        // 极端环境下若 TaskDialogIndirect 不可用，则退回 MessageBox 兜底。
        const int fallbackChoice = ShowFatalError(
            nullptr,
            MB_OKCANCEL | MB_DEFBUTTON1,
            (mainInstruction + L"\n\n" + content + L"\n\n" + expandedInfo +
             L"\n\n点击“确定”前往微软官方页面下载安装/修复 WebView2 运行库。").c_str(),
            (mainInstruction + L"\n\n" + content + L"\n\n" + expandedInfo +
             L"\n\nClick 'OK' to open the official Microsoft WebView2 download page.").c_str());
        if (fallbackChoice == IDOK) {
            OpenWebView2DownloadPage();
        }
        return;
    }

    switch (selectedButton) {
    case kWebViewRecoveryBtnAutoInstall:
        DownloadAndLaunchWebView2Bootstrapper(nullptr, chinese);
        break;
    case kWebViewRecoveryBtnOpenDownload:
        OpenWebView2DownloadPage();
        break;
    case kWebViewRecoveryBtnOpenAppsSettings:
        ShellExecuteW(nullptr, L"open", L"ms-settings:appsfeatures", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case kWebViewRecoveryBtnResetCache:
        ResetWebView2CacheWithFeedback(nullptr, chinese);
        break;
    default:
        break;
    }
}

} // namespace

void HandleWebView2StartupTimeout(HWND hwnd) {
    const std::wstring installedVersion = DetectInstalledWebView2Version();
    const WebView2FailureKind kind = installedVersion.empty()
        ? WebView2FailureKind::NotInstalled
        : WebView2FailureKind::InitTimeout;
    ShowWebView2RecoveryDialog(hwnd, kind, HRESULT_FROM_WIN32(ERROR_TIMEOUT), installedVersion);
    PostQuitMessage(1);
}

// WebView2 初始化（返回 false 表示启动失败，调用方须跳过依赖界面的后续步骤）
bool InitWebView2(HWND hwnd) {
    g_webViewReady = false;
    g_webViewRecoveryDialogShown = false;

#ifndef NDEBUG
    // 调试期故障模拟开关：通过环境变量 CONTROLLER_META_SIMULATE_WEBVIEW2_FAILURE
    // 可选值：not_installed / env_failed / controller_failed / timeout / process_failed
    {
        wchar_t simModeBuf[64] = {};
        const DWORD simLen = GetEnvironmentVariableW(
            L"CONTROLLER_META_SIMULATE_WEBVIEW2_FAILURE",
            simModeBuf,
            static_cast<DWORD>(std::size(simModeBuf)));
        if (simLen > 0 && simLen < std::size(simModeBuf)) {
            std::wstring simMode(simModeBuf);
            std::transform(simMode.begin(), simMode.end(), simMode.begin(),
                [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });

            const std::wstring detectedVersion = DetectInstalledWebView2Version();
            const std::wstring sampleVersion = detectedVersion.empty() ? L"130.0.2849.80" : detectedVersion;

            if (simMode == L"not_installed") {
                ShowWebView2RecoveryDialog(hwnd, WebView2FailureKind::NotInstalled, HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), L"");
                PostQuitMessage(1);
                return false;
            }
            if (simMode == L"env_failed") {
                ShowWebView2RecoveryDialog(hwnd, WebView2FailureKind::EnvironmentFailed, E_FAIL, sampleVersion);
                PostQuitMessage(1);
                return false;
            }
            if (simMode == L"controller_failed") {
                ShowWebView2RecoveryDialog(hwnd, WebView2FailureKind::ControllerFailed, E_ACCESSDENIED, sampleVersion);
                PostQuitMessage(1);
                return false;
            }
            if (simMode == L"timeout") {
                ShowWebView2RecoveryDialog(hwnd, WebView2FailureKind::InitTimeout, HRESULT_FROM_WIN32(ERROR_TIMEOUT), sampleVersion);
                PostQuitMessage(1);
                return false;
            }
            if (simMode == L"process_failed") {
                ShowWebView2RecoveryDialog(hwnd, WebView2FailureKind::ProcessFailed, E_FAIL, sampleVersion);
                PostQuitMessage(1);
                return false;
            }
        }
    }
#endif

    // 启动前先检测本机是否已安装 WebView2 Runtime，避免未安装时出现空白窗口。
    const std::wstring installedVersion = DetectInstalledWebView2Version();
    if (installedVersion.empty()) {
        LogToFrontend("[System] Microsoft Edge WebView2 Runtime is not installed.", "error");
        ShowWebView2RecoveryDialog(
            hwnd,
            WebView2FailureKind::NotInstalled,
            HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND),
            L"");
        PostQuitMessage(1);
        return false;
    }

    // 将 WebView2 用户数据目录放在 Local AppData 下，保持 EXE 目录整洁
    const std::wstring& userDataFolder = g_instanceConfig.webView2UserDataDir;
    
    DWORD directoryError = ERROR_SUCCESS;
    if (!EnsureDirectoryExists(userDataFolder, directoryError)) {
        LogToFrontend("[System] Failed to initialize WebView2 user data directory. Win32 error: "
            + std::to_string(directoryError), "error");
        ShowStartupDirectoryError(L"WebView2 user data", userDataFolder, directoryError);
        // 退出码 1 表示启动失败，与其它启动期致命错误保持一致。
        PostQuitMessage(1);
        return false;
    }

    LogToFrontend("[System] Starting WebView2 Environment creation...", "debug");

    // 启动初始化超时看门狗：防止运行库损坏或被安全软件静默挂起时留下永久空白窗口。
    SetTimer(hwnd, TIMER_ID_WEBVIEW_INIT_TIMEOUT, kWebViewInitTimeoutMs, nullptr);

    // 使用指定用户数据目录创建 WebView2 环境
    auto options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
    options->put_AdditionalBrowserArguments(L"--enable-features=msWebView2EnableDraggableRegions");

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userDataFolder.c_str(), options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd, installedVersion](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {

                if (FAILED(result) || !env) {
                    char errBuf[256];
                    snprintf(errBuf, sizeof(errBuf), "[System] Failed to create WebView2 Environment. HRESULT: 0x%08X", result);
                    LogToFrontend(errBuf, "error");

                    const WebView2FailureKind kind =
                        (result == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
                            ? WebView2FailureKind::NotInstalled
                            : WebView2FailureKind::EnvironmentFailed;
                    ShowWebView2RecoveryDialog(hwnd, kind, result, installedVersion);
                    // 环境创建失败后界面无法加载，退出而不是留下空窗口。
                    PostQuitMessage(1);
                    return result;
                }

                LogToFrontend("[System] WebView2 Environment created. Starting Controller creation...", "debug");
                g_webviewEnvironment = env;

                HRESULT ctrlHr = env->CreateCoreWebView2Controller(hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [hwnd, installedVersion](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(result) || !controller) {
                                char errBuf[256];
                                snprintf(errBuf, sizeof(errBuf), "[System] Failed to create WebView2 Controller. HRESULT: 0x%08X", result);
                                LogToFrontend(errBuf, "error");
                                ShowWebView2RecoveryDialog(hwnd, WebView2FailureKind::ControllerFailed, result, installedVersion);
                                // 控制器创建失败后界面无法加载，退出而不是留下空窗口。
                                PostQuitMessage(1);
                                return result;
                            }

                            LogToFrontend("[System] WebView2 Controller created successfully.", "debug");

                            g_webviewController = controller;
                            g_webviewController->get_CoreWebView2(&g_webview);

                            // 基于已保存设置初始化背景色与标题栏主题
                            AppHost::Get().SetAppTheme(hwnd, controller, SettingsManager::Get().IsDarkTheme());

                            RECT bounds;
                            GetClientRect(hwnd, &bounds);
                            g_webviewController->put_Bounds(bounds);

                            OnWebViewReady();
                            return S_OK;
                        }).Get());

                if (FAILED(ctrlHr)) {
                    char errBuf[256];
                    snprintf(errBuf, sizeof(errBuf), "[System] CreateCoreWebView2Controller call failed synchronously. HRESULT: 0x%08X", ctrlHr);
                    LogToFrontend(errBuf, "error");
                    ShowWebView2RecoveryDialog(hwnd, WebView2FailureKind::ControllerFailed, ctrlHr, installedVersion);
                    PostQuitMessage(1);
                    return ctrlHr;
                }
                return S_OK;
            }).Get());

    // 必须检查同步返回值：未安装或加载器损坏时 CreateCoreWebView2EnvironmentWithOptions 会同步失败且不触发回调。
    if (FAILED(hr)) {
        char errBuf[256];
        snprintf(errBuf, sizeof(errBuf), "[System] CreateCoreWebView2EnvironmentWithOptions failed synchronously. HRESULT: 0x%08X", hr);
        LogToFrontend(errBuf, "error");

        const WebView2FailureKind kind =
            (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
                ? WebView2FailureKind::NotInstalled
                : WebView2FailureKind::EnvironmentFailed;
        ShowWebView2RecoveryDialog(hwnd, kind, hr, installedVersion);
        PostQuitMessage(1);
        return false;
    }

    return true;
}

namespace {
#ifndef NDEBUG
std::wstring GetDevServerUrl() {
    wchar_t* envUrl = nullptr;
    size_t len = 0;
    if (_wdupenv_s(&envUrl, &len, L"CONTROLLER_META_DEV_URL") == 0 && envUrl) {
        std::wstring value(envUrl);
        free(envUrl);
        if (!value.empty()) {
            return value;
        }
    }
    return L"http://localhost:5173";
}
#endif

// 主界面 WebView 只允许加载打包前端（Release）或 Vite 开发服务器（Debug）。
// 任何消息与导航都必须来自该 origin，避免页面跳转/注入获得原生命令通道。
bool IsAllowedMainWebViewSource(const std::wstring& source) {
#ifdef NDEBUG
    return StartsWithCaseInsensitive(source, L"https://app.assets/");
#else
    const std::wstring devServerUrl = GetDevServerUrl();
    return IsSameOriginAllowingLoopback(source, devServerUrl);
#endif
}
} // namespace

void OnWebViewReady() {
    if (!g_webview) return;
    g_webViewReady = true;
    if (g_hwnd) {
        KillTimer(g_hwnd, TIMER_ID_WEBVIEW_INIT_TIMEOUT);
    }
    AppHost::Get().SetWebView(g_webview);

    // 监听 WebView2 核心进程崩溃，避免运行库损坏或显卡驱动异常时留下永久空白窗口。
    g_webview->add_ProcessFailed(
        Callback<ICoreWebView2ProcessFailedEventHandler>(
            [](ICoreWebView2* sender, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                COREWEBVIEW2_PROCESS_FAILED_KIND failedKind = COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
                if (args) {
                    args->get_ProcessFailedKind(&failedKind);
                }

                char errBuf[256];
                snprintf(errBuf, sizeof(errBuf),
                    "[System] WebView2 ProcessFailed triggered. Kind: %d",
                    static_cast<int>(failedKind));
                LogToFrontend(errBuf, "error");

                if (failedKind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
                    failedKind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED) {
                    ShowWebView2RecoveryDialog(
                        g_hwnd,
                        WebView2FailureKind::ProcessFailed,
                        E_FAIL,
                        DetectInstalledWebView2Version());
                    PostQuitMessage(1);
                }
                return S_OK;
            }).Get(), nullptr);

    ComPtr<ICoreWebView2Settings> settings;
    g_webview->get_Settings(&settings);
    settings->put_AreDefaultContextMenusEnabled(FALSE);
    settings->put_IsZoomControlEnabled(FALSE);
    settings->put_AreHostObjectsAllowed(FALSE);
#ifdef NDEBUG
    settings->put_AreDevToolsEnabled(FALSE);
#endif

    // 导航边界：只允许受信任的 UI origin 在应用内加载；外链交给默认浏览器
    g_webview->add_NavigationStarting(
        Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                LPWSTR uriRaw = nullptr;
                if (FAILED(args->get_Uri(&uriRaw)) || !uriRaw) {
                    return S_OK;
                }

                const std::wstring uri(uriRaw);
                CoTaskMemFree(uriRaw);

                if (StartsWithCaseInsensitive(uri, L"about:blank")) {
                    return S_OK;
                }

                if (IsAllowedMainWebViewSource(uri)) {
                    return S_OK;
                }

                args->put_Cancel(TRUE);
                if (!OpenExternalUrl(uri)) {
                    LogToFrontend("[Security] Blocked WebView navigation to an untrusted URL.", "warn");
                }
                return S_OK;
            }).Get(), nullptr);

    // 禁止在应用内创建新窗口，外链一律交给默认浏览器
    g_webview->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                LPWSTR uriRaw = nullptr;
                if (SUCCEEDED(args->get_Uri(&uriRaw)) && uriRaw) {
                    const std::wstring uri(uriRaw);
                    CoTaskMemFree(uriRaw);
                    OpenExternalUrl(uri);
                }
                args->put_Handled(TRUE);
                return S_OK;
            }).Get(), nullptr);

    g_webview->add_WebMessageReceived(
        Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [](ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                LPWSTR sourceRaw = nullptr;
                if (FAILED(args->get_Source(&sourceRaw)) || !sourceRaw) {
                    return S_OK;
                }

                const std::wstring source(sourceRaw);
                CoTaskMemFree(sourceRaw);

                if (!IsAllowedMainWebViewSource(source)) {
                    LogToFrontend("[Security] Dropped IPC message from an untrusted origin.", "warn");
                    return S_OK;
                }

                wchar_t* messageRaw = nullptr;
                HRESULT hr = args->TryGetWebMessageAsString(&messageRaw);
                
                // 非纯字符串消息（如 JSON 对象）回退为按 JSON 读取
                if (FAILED(hr)) {
                    hr = args->get_WebMessageAsJson(&messageRaw);
                }

                if (SUCCEEDED(hr) && messageRaw) {
                    HandleWebMessage(std::wstring(messageRaw));
                    CoTaskMemFree(messageRaw);
                }
                return S_OK;
            }).Get(), nullptr);

    // 背景图切到独立虚拟主机，主 UI 继续沿用旧的 app.assets origin，避免 localStorage 域变化
    g_webview->AddWebResourceRequestedFilter(L"https://app.media/bg_image*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_IMAGE);
    g_webview->add_WebResourceRequested(
        Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [](ICoreWebView2* sender, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                ComPtr<ICoreWebView2WebResourceRequest> request;
                args->get_Request(&request);
                
                LPWSTR uriRaw = nullptr;
                request->get_Uri(&uriRaw);
                std::wstring uri(uriRaw);
                CoTaskMemFree(uriRaw);

                if (uri.find(L"https://app.media/bg_image") == 0) {
                    const std::wstring bgPath = SettingsManager::Get().GetAppDataDir() + L"\\bg_image.img";

                    IStream* stream = nullptr;
                    if (SUCCEEDED(SHCreateStreamOnFileW(bgPath.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, &stream))) {
                        ComPtr<ICoreWebView2Environment> env;
                        ComPtr<ICoreWebView2_2> webview2;
                        if (SUCCEEDED(g_webview.As(&webview2))) {
                            webview2->get_Environment(&env);
                            ComPtr<ICoreWebView2WebResourceResponse> response;
                            env->CreateWebResourceResponse(stream, 200, L"OK", L"Access-Control-Allow-Origin: *\nContent-Type: image/jpeg", &response);
                            args->put_Response(response.Get());
                            stream->Release();
                            return S_OK;
                        }
                    } else {
                        ComPtr<ICoreWebView2Environment> env;
                        ComPtr<ICoreWebView2_2> webview2;
                        if (SUCCEEDED(g_webview.As(&webview2))) {
                            webview2->get_Environment(&env);
                            ComPtr<ICoreWebView2WebResourceResponse> response;
                            env->CreateWebResourceResponse(nullptr, 404, L"Not Found", L"Access-Control-Allow-Origin: *", &response);
                            args->put_Response(response.Get());
                            return S_OK;
                        }
                    }
                }
                return S_OK;
            }).Get(), nullptr);

#ifdef NDEBUG
    ComPtr<ICoreWebView2_3> webview3;
    if (SUCCEEDED(g_webview.As(&webview3))) {
        HRESULT mapHr = webview3->SetVirtualHostNameToFolderMapping(
            L"app.assets",
            g_instanceConfig.frontendAssetsDir.c_str(),
            COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
        if (FAILED(mapHr)) {
            char errBuf[256];
            snprintf(errBuf, sizeof(errBuf), "[System] Failed to set frontend folder mapping. HRESULT: 0x%08X", mapHr);
            LogToFrontend(errBuf, "error");
        }
    } else {
        LogToFrontend("[System] ICoreWebView2_3 unavailable; frontend folder mapping disabled.", "error");
    }

    g_webview->Navigate(L"https://app.assets/index.html");
    ToolWindowManager::Get().Initialize(
        GetModuleHandleW(nullptr),
        g_hwnd,
        g_mainThreadId,
        g_webviewEnvironment,
        g_instanceConfig.frontendAssetsDir,
        L"https://app.assets/index.html");
#else
    // 开发模式：指向 Vite 开发服务器（支持 CONTROLLER_META_DEV_URL 覆盖，与 IPC 来源校验共用配置）
    const std::wstring devUrl = GetDevServerUrl();
    g_webview->Navigate(devUrl.c_str());
    ToolWindowManager::Get().Initialize(
        GetModuleHandleW(nullptr),
        g_hwnd,
        g_mainThreadId,
        g_webviewEnvironment,
        g_instanceConfig.frontendAssetsDir,
        devUrl);
#endif

    LogToFrontend("ControllerMeta Backend Initialized. WebView2 Bridge established.");
}

// ─── Data Push to Frontend (DataPipeline.cpp) ─────
void HandleWebMessage(const std::wstring& message) {
    IpcRouter::Get().RouteMessage(message);
}
