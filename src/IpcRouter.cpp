#include "IpcRouter.h"
#include <Windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <filesystem>
#include <wrl.h>
#include <string_view>
#include <unordered_map>

#include "GamepadManager.h"
#include "GamepadHID.h"
#include "HidMonitorService.h"
#include "DesktopOverlayWindowManager.h"
#include "OverlayServer.h"
#include "AppHost.h"
#include "SettingsManager.h"
#include "DataPipeline.h"
#include "DeviceDatabase.h"
#include "ISteamService.h"
#include "DataSource.h"
#include "Logger.h"
#include "UpdateChecker.h"
#include "BuildInfo.h"
#include "Utils.h"
#include "AdaptiveTrigger.h"
#include "protocols/ProviderAcquisitionMode.h"
#include "DeviceFilter.h"
#include "GameInputHelper.h"
#include "tools/ToolWindowManager.h"

#include "rapidjson/document.h"
#include "rapidjson/writer.h"
#include "rapidjson/stringbuffer.h"

using namespace rapidjson;
using Microsoft::WRL::ComPtr;

// 引用自 ControllerMeta.cpp 的全局对象
extern HWND g_hwnd;
extern ComPtr<ICoreWebView2Controller> g_webviewController;
extern ComPtr<ICoreWebView2> g_webview;
extern GamepadManager g_gamepadManager;
extern GameInputHelper g_gameInputHelper;
extern OverlayServer g_overlayServer;
extern DesktopOverlayWindowManager g_desktopOverlayWindowManager;
extern UINT g_currentTimerIntervalMs;
extern bool g_highResTimerActive;
extern void RequestAppExit();
extern void RequestClearCurrentInstanceAppDataAndExit();
#ifdef CM_STEAM_BUILD
extern bool g_steamInputDataMode;
#endif



const UINT_PTR TIMER_ID_FLUSH = 1;
const UINT TIMER_INTERVAL_MS = 16;
constexpr unsigned long long kMaxBackgroundImageBytes = 32ull * 1024ull * 1024ull;

const char* ResolveFrontendAchievementApiName(const Document& doc) {
    if (!doc.HasMember("achievement") || !doc["achievement"].IsString()) {
        return nullptr;
    }

    const std::string achievement = doc["achievement"].GetString();
    if (achievement == "contra_code") {
        return "ACH_CTR_CONTRA_CODE";
    }

    return nullptr;
}

IpcRouter& IpcRouter::Get() {
    static IpcRouter instance;
    return instance;
}

void IpcRouter::RouteMessage(const std::wstring& message, Surface surface) {
    // 桌面 Overlay 与独立工具窗口不走主窗口全量 IPC 路由：
    // Overlay 拒绝全部 IPC；ToolWindow 由 ToolWindowManager::HandleToolMessage 独立白名单处理。
    if (surface == Surface::DesktopOverlay || surface == Surface::ToolWindow) {
        return;
    }

    std::string utf8 = WideToUtf8(message);
    Document doc;
    doc.Parse(utf8.c_str());

    if (doc.HasParseError() || !doc.HasMember("type") || !doc["type"].IsString()) {
        return;
    }

    std::string_view type = doc["type"].GetString();

    enum class MessageCategory {
        App,
        Gamepad,
        Settings,
        Database
    };

    static const std::unordered_map<std::string_view, MessageCategory> s_routeTable = {
        // App 域
        { "frontend_ready", MessageCategory::App },
        { "open_url", MessageCategory::App },
        { "open_logs_folder", MessageCategory::App },
        { "check_update", MessageCategory::App },
        { "start_download_update", MessageCategory::App },
        { "cancel_download_update", MessageCategory::App },
        { "apply_update", MessageCategory::App },
        { "clear_app_data", MessageCategory::App },
        { "exit_app", MessageCategory::App },
        { "resize_window", MessageCategory::App },
        { "select_bg_image", MessageCategory::App },
        { "delete_bg_image", MessageCategory::App },
        { "set_theme", MessageCategory::App },
        { "unlock_frontend_achievement", MessageCategory::App },
        { "tool_open", MessageCategory::App },
        { "tool_close", MessageCategory::App },
        { "tool_list_open", MessageCategory::App },

        // Gamepad 域
        { "set_imu_streaming", MessageCategory::Gamepad },
        { "trigger_linkage", MessageCategory::Gamepad },
        { "set_player_led", MessageCategory::Gamepad },
        { "set_lightbar", MessageCategory::Gamepad },
        { "set_adaptive_trigger", MessageCategory::Gamepad },
        { "rumble", MessageCategory::Gamepad },
        { "select_device", MessageCategory::Gamepad },
        { "force_reset_devices", MessageCategory::Gamepad },
        { "get_device_detail", MessageCategory::Gamepad },
        { "get_debug_report", MessageCategory::Gamepad },
        { "set_hid_monitor_enabled", MessageCategory::Gamepad },
        { "get_hid_monitor_snapshot", MessageCategory::Gamepad },
        { "probe_hid_feature_reports", MessageCategory::Gamepad },
        { "set_rumble_channels", MessageCategory::Gamepad },
        { "update_motion_settings", MessageCategory::Gamepad },
        { "trigger_motion_reset", MessageCategory::Gamepad },
        { "start_gyro_calibration", MessageCategory::Gamepad },
        { "cancel_gyro_calibration", MessageCategory::Gamepad },
        { "reset_gyro_bias", MessageCategory::Gamepad },
        { "update_latency_settings", MessageCategory::Gamepad },
        { "set_latency_recording", MessageCategory::Gamepad },
        { "clear_latency_history", MessageCategory::Gamepad },
        { "set_device_data_source", MessageCategory::Gamepad },

        // Settings 域
        { "set_push_interval", MessageCategory::Settings },
        { "set_overlay_server", MessageCategory::Settings },
        { "get_overlay_info", MessageCategory::Settings },
        { "update_overlay_theme", MessageCategory::Settings },
        { "update_overlay_settings", MessageCategory::Settings },
        { "update_overlay_styles", MessageCategory::Settings },
        { "update_overlay_visualizer_layout", MessageCategory::Settings },
        { "create_desktop_overlay", MessageCategory::Settings },
        { "update_desktop_overlay", MessageCategory::Settings },
        { "delete_desktop_overlay", MessageCategory::Settings },
        { "list_desktop_overlays", MessageCategory::Settings },
        { "desktop_overlay_scale_step", MessageCategory::Settings },
        { "desktop_overlay_apply_scale", MessageCategory::Settings },
        { "set_desktop_overlay_edit_mode", MessageCategory::Settings },
        { "set_auto_check_update", MessageCategory::Settings },
        { "set_background_push", MessageCategory::Settings },
        { "set_minimize_to_tray", MessageCategory::Settings },
        { "set_unified_device_recognition", MessageCategory::Settings },
        { "get_device_filter_state", MessageCategory::Settings },
        { "add_device_filter_rule", MessageCategory::Settings },
        { "remove_device_filter_rule", MessageCategory::Settings },
        { "toggle_device_filter_rule", MessageCategory::Settings },
        { "update_device_filter_rule", MessageCategory::Settings },
        { "set_report_window", MessageCategory::Settings },
        { "set_calculation_method", MessageCategory::Settings },
        { "set_acquisition_mode", MessageCategory::Settings },
        { "set_steaminput_mode", MessageCategory::Settings },
        { "set_gameinput_report_interval", MessageCategory::Settings },
        { "set_gameinput_acquisition_mode", MessageCategory::Settings },
        { "set_gameinput_stats_only_mode", MessageCategory::Settings },
        { "set_gameinput_stats_only_raw_latency", MessageCategory::Settings },
        { "set_stats_only_raw_latency", MessageCategory::Settings },
        { "get_steam_status", MessageCategory::Settings },

        // Database 域
        { "save_user_device", MessageCategory::Database },
        { "delete_user_device", MessageCategory::Database },
        { "get_user_device", MessageCategory::Database },
        { "load_settings", MessageCategory::Database },
        { "save_settings", MessageCategory::Database }
    };

    auto it = s_routeTable.find(type);
    if (it == s_routeTable.end()) {
        return;
    }

    std::string typeStr(type);
    switch (it->second) {
    case MessageCategory::App:
        HandleAppMessage(typeStr, doc, message);
        break;
    case MessageCategory::Gamepad:
        HandleGamepadMessage(typeStr, doc, message);
        break;
    case MessageCategory::Settings:
        HandleSettingsMessage(typeStr, doc, message);
        break;
    case MessageCategory::Database:
        HandleDatabaseMessage(typeStr, doc, message);
        break;
    }
}

void IpcRouter::HandleAppMessage(const std::string& type, const Document& doc, const std::wstring& message) {
    if (type == "frontend_ready") {
        if (!AppHost::Get().IsFrontendReady()) {
            AppHost::Get().SetFrontendReady(true);
            LogToFrontend("Backend handshake via frontend_ready successful. Flushing logs...", "debug");
            DataPipeline::Get().PushDeviceListToFrontend();
            DataPipeline::Get().PostSteamStatus();
            if (SettingsManager::Get().autoCheckUpdate) {
                TriggerUpdateCheck();
            }
        } else {
            DataPipeline::Get().PushDeviceListToFrontend();
        }
    }
    else if (type == "open_url") {
        if (doc.HasMember("url") && doc["url"].IsString()) {
            const std::string url = doc["url"].GetString();
            const std::wstring wideUrl = Utf8ToWide(url);
            if (!OpenExternalUrl(wideUrl)) {
                LogToFrontend("[Security] Blocked external URL open request.", "warn");
            }
        }
    }
    else if (type == "open_logs_folder") {
        std::wstring logsDir = AppHost::Get().GetLogsDir();
        if (logsDir.empty()) {
            const std::wstring appDataDir = SettingsManager::Get().GetAppDataDir();
            if (!appDataDir.empty()) {
                logsDir = appDataDir + L"\\logs";
            }
        }
        if (logsDir.empty() || !OpenDirectoryInExplorer(logsDir)) {
            LogToFrontend("Failed to open logs folder.", "warn");
        }
    }
    else if (type == "set_theme") {
        if (doc.HasMember("theme") && doc["theme"].IsString()) {
            const std::string theme = doc["theme"].GetString();
            SettingsManager::Get().appTheme = theme;
            const bool isDark = (theme == "dark");
            AppHost::Get().SetAppTheme(g_hwnd, g_webviewController, isDark);
            ToolWindowManager::Get().BroadcastTheme(isDark);
        }
    }
    else if (type == "tool_open") {
        if (doc.HasMember("toolId") && doc["toolId"].IsString()) {
            ToolWindowManager::Get().OpenTool(doc["toolId"].GetString());
        }
    }
    else if (type == "tool_close") {
        if (doc.HasMember("toolId") && doc["toolId"].IsString()) {
            ToolWindowManager::Get().CloseTool(doc["toolId"].GetString());
        }
    }
    else if (type == "tool_list_open") {
        ToolWindowManager::Get().NotifyMainWindowOpenTools();
    }
    else if (type == "check_update") {
        TriggerUpdateCheck();
    }
    else if (type == "start_download_update") {
        const bool useMirror = doc.HasMember("useMirror") && doc["useMirror"].IsBool()
            ? doc["useMirror"].GetBool()
            : false;
        StartDownloadUpdateAsync(useMirror);
    }
    else if (type == "cancel_download_update") {
        CancelDownloadUpdate();
    }
    else if (type == "apply_update") {
        ApplyUpdateAndRestart();
    }
    else if (type == "resize_window") {
        if (doc.HasMember("width") && doc["width"].IsInt() && doc.HasMember("height") && doc["height"].IsInt()) {
            int targetW = doc["width"].GetInt();
            int targetH = doc["height"].GetInt();
            const HDC hScreenDC = GetDC(nullptr);
            const int dpiX = GetDeviceCaps(hScreenDC, LOGPIXELSX);
            ReleaseDC(nullptr, hScreenDC);
            const float dpiScale = dpiX / 96.0f;
            const int clientW = static_cast<int>(targetW * dpiScale);
            const int clientH = static_cast<int>(targetH * dpiScale);

            RECT clientRect = { 0, 0, clientW, clientH };
            using PFN_AdjustWindowRectExForDpi = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
            static auto pfnAdjustForDpi = reinterpret_cast<PFN_AdjustWindowRectExForDpi>(
                GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
            if (pfnAdjustForDpi && dpiX > 0) {
                pfnAdjustForDpi(&clientRect, WS_OVERLAPPEDWINDOW, FALSE, 0, dpiX);
            } else {
                AdjustWindowRectEx(&clientRect, WS_OVERLAPPEDWINDOW, FALSE, 0);
            }
            const int outerW = clientRect.right - clientRect.left;
            const int outerH = clientRect.bottom - clientRect.top;
            SetWindowPos(g_hwnd, nullptr, 0, 0, outerW, outerH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    else if (type == "select_bg_image") {
        OPENFILENAMEW ofn = { 0 };
        wchar_t szFile[260] = { 0 };
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = g_hwnd;
        ofn.lpstrFile = szFile;
        ofn.nMaxFile = sizeof(szFile) / sizeof(wchar_t);
        ofn.lpstrFilter = L"Images\0*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.gif\0All Files\0*.*\0";
        ofn.nFilterIndex = 1;
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            std::error_code sizeError;
            const auto imageSize = std::filesystem::file_size(ofn.lpstrFile, sizeError);
            if (sizeError || imageSize > kMaxBackgroundImageBytes) {
                AppHost::Get().ShowToast("toast.background_image_too_large", "warn", 3500);
                return;
            }

            std::wstring bgPath = SettingsManager::Get().GetAppDataDir() + L"\\bg_image.img";
            if (CopyFileW(ofn.lpstrFile, bgPath.c_str(), FALSE)) {
                PostJson("{\"type\":\"bg_image_selected\"}");
            }
        }
    }
    else if (type == "delete_bg_image") {
        std::wstring bgPath = SettingsManager::Get().GetAppDataDir() + L"\\bg_image.img";
        DeleteFileW(bgPath.c_str());
    }
    else if (type == "clear_app_data") {
        RequestClearCurrentInstanceAppDataAndExit();
    }
    else if (type == "exit_app") {
        RequestAppExit();
    }
    else if (type == "unlock_frontend_achievement") {
        const char* apiName = ResolveFrontendAchievementApiName(doc);
        if (!apiName) {
            LogToFrontend("[Steam] Ignored unknown frontend achievement unlock request.", "warn");
            return;
        }
        LogToFrontend(std::string("[Steam] Frontend achievement request accepted: ") + doc["achievement"].GetString(), "info");
        SteamService().UnlockAchievement(apiName);
    }
}

// 前端只会在最近一次 rumble_session 之后下发震动命令；缺字段按空会话处理，
// 让会话校验统一拒绝并记录，而不是每个命令各写一遍取值逻辑。
static std::string ReadRumbleSession(const Document& doc) {
    if (!doc.HasMember("rumbleSession") || !doc["rumbleSession"].IsString()) return {};
    return doc["rumbleSession"].GetString();
}

void IpcRouter::HandleGamepadMessage(const std::string& type, const Document& doc, const std::wstring& message) {
    if (type == "set_imu_streaming") {
        bool enabled = doc.HasMember("enabled") && doc["enabled"].IsBool() ? doc["enabled"].GetBool() : false;
        DataPipeline::Get().SetImuStreaming(enabled);
        LogToFrontend(std::string("[IMU] Streaming ") + (enabled ? "enabled" : "disabled"), "debug");

        // 启用时发送当前校准状态（如果有）
        if (enabled) {
            auto device = g_gamepadManager.GetActiveDevice();
            if (device && device->HasIMU()) {
                // 触发一次 IMU 数据推送，包含校准状态
                DataPipeline::Get().FlushIMUData();
            }
        }
    }
    else if (type == "trigger_linkage") {
        if (!DataPipeline::Get().IsRumbleSessionCurrent(ReadRumbleSession(doc))) return;
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            bool enable = doc["enabled"].GetBool();
            DataPipeline::Get().SetTriggerLinkage(enable);
            if (!enable) DataPipeline::Get().UpdateTriggerLinkageState(0, 0);
        }
    }
    else if (type == "rumble") {
        if (!DataPipeline::Get().IsRumbleSessionCurrent(ReadRumbleSession(doc))) return;
        if (doc.HasMember("left") && doc["left"].IsNumber() && doc.HasMember("right") && doc["right"].IsNumber()) {
            double left = doc["left"].GetDouble();
            double right = doc["right"].GetDouble();
            const float leftF  = std::clamp((float)(left  / 65535.0), 0.0f, 1.0f);
            const float rightF = std::clamp((float)(right / 65535.0), 0.0f, 1.0f);

            // 可选独立扳机通道（EZVG 四通道震动文件）。
            // 缺省时保持旧行为：扳机跟随主电机联动。
            const bool hasTrigger =
                doc.HasMember("triggerLeft") && doc["triggerLeft"].IsNumber() &&
                doc.HasMember("triggerRight") && doc["triggerRight"].IsNumber();

            if (hasTrigger) {
                const float trigL = std::clamp((float)(doc["triggerLeft"].GetDouble()  / 65535.0), 0.0f, 1.0f);
                const float trigR = std::clamp((float)(doc["triggerRight"].GetDouble() / 65535.0), 0.0f, 1.0f);
                DataPipeline::Get().UpdateManualRumble(leftF, rightF, trigL, trigR);
            } else {
                DataPipeline::Get().UpdateTriggerLinkageState(leftF, rightF);
            }
        }
    }
    else if (type == "set_rumble_channels") {
        if (doc.HasMember("gripEnabled") && doc["gripEnabled"].IsBool() &&
            doc.HasMember("triggerEnabled") && doc["triggerEnabled"].IsBool()) {
            DataPipeline::Get().SetRumbleChannels(
                doc["gripEnabled"].GetBool(),
                doc["triggerEnabled"].GetBool());
        }
    }
    else if (type == "set_lightbar") {
        if (doc.HasMember("r") && doc["r"].IsInt() && doc.HasMember("g") && doc["g"].IsInt() && doc.HasMember("b") && doc["b"].IsInt()) {
            DataPipeline::Get().SetLightBar((uint8_t)doc["r"].GetInt(), (uint8_t)doc["g"].GetInt(), (uint8_t)doc["b"].GetInt());
        }
    }
    else if (type == "set_player_led") {
        if (doc.HasMember("mask") && doc["mask"].IsInt()) {
            DataPipeline::Get().SetPlayerLED((uint8_t)doc["mask"].GetInt());
        }
    }
    else if (type == "set_adaptive_trigger") {
        auto parseEffect = [](const Value& v) -> AdaptiveTriggerEffect {
            AdaptiveTriggerEffect eff;
            if (!v.IsObject()) return eff;
            if (v.HasMember("mode")) {
                if (v["mode"].IsInt()) {
                    eff.mode = static_cast<AdaptiveTriggerMode>(v["mode"].GetInt());
                } else if (v["mode"].IsString()) {
                    std::string m = v["mode"].GetString();
                    if (m == "off") eff.mode = AdaptiveTriggerMode::Off;
                    else if (m == "feedback" || m == "rigid") eff.mode = AdaptiveTriggerMode::Feedback;
                    else if (m == "weapon") eff.mode = AdaptiveTriggerMode::Weapon;
                    else if (m == "vibration" || m == "pulse") eff.mode = AdaptiveTriggerMode::Vibration;
                    else if (m == "slope") eff.mode = AdaptiveTriggerMode::Slope;
                    else if (m == "machine") eff.mode = AdaptiveTriggerMode::Machine;
                }
            }
            if (v.HasMember("startPos") && v["startPos"].IsInt()) eff.startPos = static_cast<uint8_t>(v["startPos"].GetInt());
            if (v.HasMember("endPos") && v["endPos"].IsInt()) eff.endPos = static_cast<uint8_t>(v["endPos"].GetInt());
            if (v.HasMember("strength") && v["strength"].IsInt()) eff.strength = static_cast<uint8_t>(v["strength"].GetInt());
            if (v.HasMember("endStrength") && v["endStrength"].IsInt()) eff.endStrength = static_cast<uint8_t>(v["endStrength"].GetInt());
            if (v.HasMember("frequency") && v["frequency"].IsInt()) eff.frequency = static_cast<uint8_t>(v["frequency"].GetInt());
            return eff;
        };

        if (doc.HasMember("left") && doc["left"].IsObject()) {
            DataPipeline::Get().SetAdaptiveTrigger(false, parseEffect(doc["left"]));
        }
        if (doc.HasMember("right") && doc["right"].IsObject()) {
            DataPipeline::Get().SetAdaptiveTrigger(true, parseEffect(doc["right"]));
        }
    }
    else if (type == "select_device") {
        if (doc.HasMember("id") && doc["id"].IsString()) {
            std::string id = doc["id"].GetString();
            DataPipeline::Get().StopAllVibration();
            g_gamepadManager.SetSelectedDeviceId(id);
            DataPipeline::Get().SetAutoSelectDone(true);
            LogToFrontend("[Backend] Device selected: " + id, "debug");
            DataPipeline::Get().PushDeviceListToFrontend();
        }
    }
    else if (type == "force_reset_devices") {
        DataPipeline::Get().StopAllVibration();
        DataPipeline::Get().SetAutoSelectDone(false);
        g_gamepadManager.ForceResetDevices();
    }
    else if (type == "get_device_detail" || type == "get_debug_report") {
        auto active = g_gamepadManager.GetActiveDevice();

        // 汇总当前设备（按 ContainerId 聚合）的底层驱动与协议能力，供设备详情和调试报告共用
        auto buildProtocolCapabilities = [&](const Value* hidCapsVal, Document::AllocatorType& alloc) -> Value {
            DeviceFilter::DeviceProtocolProbeInput probe;
            if (active) {
                probe.containerId = active->GetContainerId();
                probe.devicePath = Utf8ToWide(active->GetDevicePath());
                probe.vendorId = active->GetVendorId();
                probe.productId = active->GetProductId();
                probe.activeProtocol = active->GetProtocolString();
                probe.supportsXInput = active->SupportsXInput() ||
                    active->GetResolvedXInputIndex() >= 0 ||
                    active->GetProtocol() == GamepadProtocol::XInput;
                probe.hasHid = active->GetProtocol() == GamepadProtocol::HID;
                probe.hasDInput = active->GetProtocol() == GamepadProtocol::DirectInput;
                probe.hasSteamInput = active->GetProtocol() == GamepadProtocol::SteamInput ||
                    active->GetSteamInputHandle() != 0;
                probe.hasGameInput = active->GetProtocol() == GamepadProtocol::GameInput;

                if (probe.containerId != GUID_NULL) {
                    for (const auto& dev : g_gamepadManager.GetAllDevices()) {
                        if (!dev || dev->GetContainerId() != probe.containerId) continue;
                        switch (dev->GetProtocol()) {
                            case GamepadProtocol::XInput: probe.supportsXInput = true; break;
                            case GamepadProtocol::HID: probe.hasHid = true; break;
                            case GamepadProtocol::DirectInput: probe.hasDInput = true; break;
                            case GamepadProtocol::SteamInput: probe.hasSteamInput = true; break;
                            case GamepadProtocol::GameInput: probe.hasGameInput = true; break;
                        }
                    }
                    for (const auto& snap : g_gameInputHelper.GetDeviceSnapshots()) {
                        if (snap.containerId == probe.containerId) {
                            probe.hasGameInput = true;
                            break;
                        }
                    }
                }
            }
            if (hidCapsVal && hidCapsVal->IsObject()) {
                auto readU16 = [&](const char* key) -> uint16_t {
                    if (hidCapsVal->HasMember(key) && (*hidCapsVal)[key].IsUint()) {
                        return static_cast<uint16_t>((*hidCapsVal)[key].GetUint());
                    }
                    return 0;
                };
                probe.usagePage = readU16("usagePage");
                probe.usage = readU16("usage");
                probe.inputReportBytes = readU16("inputReportByteLength");
                probe.outputReportBytes = readU16("outputReportByteLength");
                probe.featureReportBytes = readU16("featureReportByteLength");
            }
            return DeviceFilter::SerializeDeviceProtocolCapabilities(
                DeviceFilter::DetectDeviceProtocolCapabilities(probe), alloc);
        };

        if (type == "get_device_detail") {
            std::string jsonArray = active ? "[" + active->GetDeviceInfoJSON() + "]" : "[]";
            Document resp; resp.SetObject(); auto& a = resp.GetAllocator();
            resp.AddMember("type", "device_detail", a);
            resp.AddMember("deviceId", Value(active ? active->GetDevicePath().c_str() : "", a), a);
            if (doc.HasMember("requestId") && doc["requestId"].IsString()) {
                resp.AddMember("requestId", Value(doc["requestId"].GetString(), a), a);
            }
            Document data; data.Parse(jsonArray.c_str());
            if (!data.HasParseError() && data.IsArray()) {
                if (active && !data.Empty() && data[0].IsObject()) {
                    const Value* hidInfo = data[0].HasMember("hidInfo") ? &data[0]["hidInfo"] : nullptr;
                    data[0].AddMember("protocolCapabilities",
                        buildProtocolCapabilities(hidInfo, data.GetAllocator()), data.GetAllocator());
                }
                resp.AddMember("data", Value(data, a), a);
            } else {
                resp.AddMember("data", Value(kArrayType), a);
            }
            StringBuffer buf; Writer<StringBuffer> w(buf); resp.Accept(w); PostJson(buf.GetString());
        } else {
            std::string report = active ? active->GetDebugReportJSON() : "{}";
            Document resp; resp.SetObject(); auto& a = resp.GetAllocator();
            resp.AddMember("type", "debug_report", a);
            resp.AddMember("deviceId", Value(active ? active->GetDevicePath().c_str() : "", a), a);
            if (doc.HasMember("requestId") && doc["requestId"].IsString()) {
                resp.AddMember("requestId", Value(doc["requestId"].GetString(), a), a);
            }
            Document data; data.Parse(report.c_str());
            if (data.HasParseError() || !data.IsObject()) data.SetObject();
            Document diagnostics;
            diagnostics.Parse(DataPipeline::Get().GetRumbleDiagnosticsJSON().c_str());
            data.AddMember("rumbleDiagnostics", Value(diagnostics, data.GetAllocator()), data.GetAllocator());
            if (active) {
                const Value* hidCaps = data.HasMember("hidCaps") ? &data["hidCaps"] : nullptr;
                data.AddMember("protocolCapabilities",
                    buildProtocolCapabilities(hidCaps, data.GetAllocator()), data.GetAllocator());
            }
            resp.AddMember("data", Value(data, a), a);
            StringBuffer buf; Writer<StringBuffer> w(buf); resp.Accept(w); PostJson(buf.GetString());
            StringBuffer reportBuffer; Writer<StringBuffer> reportWriter(reportBuffer);
            data.Accept(reportWriter);
            LogToFrontend("[DebugReport] " + std::string(reportBuffer.GetString()), "debug");
        }
    }
    else if (type == "set_hid_monitor_enabled") {
        const bool enabled = doc.HasMember("enabled") && doc["enabled"].IsBool() && doc["enabled"].GetBool();
        HidMonitorService::Get().SetEnabled(enabled);
        if (enabled) {
            HidMonitorService::Get().NotifyDeviceContextChanged();
        }
    }
    else if (type == "get_hid_monitor_snapshot") {
        HidMonitorService::Get().RequestSnapshot();
    }
    else if (type == "probe_hid_feature_reports") {
        HidMonitorService::Get().RequestFeatureProbe();
    }
    else if (type == "update_motion_settings") {
        if (doc.HasMember("settings") && doc["settings"].IsString()) {
            g_overlayServer.SetMotionSettings(doc["settings"].GetString());
        }
    }
    else if (type == "trigger_motion_reset") {
        g_overlayServer.TriggerMotionReset();
    }
    else if (type == "start_gyro_calibration") {
        if (!DataPipeline::Get().CanCalibrateGyro()) return;
        int duration = 5000; // 默认5秒
        if (doc.HasMember("duration") && doc["duration"].IsInt()) {
            duration = doc["duration"].GetInt();
        }
        auto device = g_gamepadManager.GetActiveDevice();
        if (!device) {
            LogToFrontend("[Gyro] No active device", "warn");
            return;
        }
        if (!device->HasIMU()) {
            LogToFrontend("[Gyro] Device does not support IMU", "warn");
            return;
        }
        GamepadHID* hidDevice = dynamic_cast<GamepadHID*>(device.get());
        if (!hidDevice) {
            LogToFrontend("[Gyro] Device is not a HID device", "warn");
            return;
        }
        hidDevice->StartGyroCalibration(duration);
        LogToFrontend("[Gyro] Calibration started", "info");
    }
    else if (type == "cancel_gyro_calibration") {
        auto device = g_gamepadManager.GetActiveDevice();
        if (device && device->HasIMU()) {
            GamepadHID* hidDevice = dynamic_cast<GamepadHID*>(device.get());
            if (hidDevice) {
                hidDevice->CancelGyroCalibration();
                LogToFrontend("[Gyro] Calibration cancelled", "info");
            }
        }
    }
    else if (type == "reset_gyro_bias") {
        if (!DataPipeline::Get().CanCalibrateGyro()) return;
        auto device = g_gamepadManager.GetActiveDevice();
        if (device && device->HasIMU()) {
            GamepadHID* hidDevice = dynamic_cast<GamepadHID*>(device.get());
            if (hidDevice) {
                hidDevice->ResetGyroBias();
                LogToFrontend("[Gyro] Bias reset to default", "info");
            }
        }
    }
    else if (type == "update_latency_settings") {
        if (doc.HasMember("onlyOnStickChange") && doc["onlyOnStickChange"].IsBool()) {
            bool onlyStick = doc["onlyOnStickChange"].GetBool();
            DataPipeline::Get().SetLatencyOnlyOnStickChange(onlyStick);
            char msg[64]; snprintf(msg, sizeof(msg), "[Latency] Mode changed: %s", onlyStick ? "Stick Change Only" : "Every Packet");
            LogToFrontend(msg, "info");
        }
    }
    else if (type == "set_latency_recording") {
        if (doc.HasMember("recording") && doc["recording"].IsBool()) {
            bool recording = doc["recording"].GetBool();
            DataPipeline::Get().SetLatencyRecording(recording);
            char msg[64]; snprintf(msg, sizeof(msg), "[Latency] Recording: %s", recording ? "Started" : "Stopped");
            LogToFrontend(msg, "info");
        }
    }
    else if (type == "clear_latency_history") {
        DataPipeline::Get().ClearLatencyHistory();
        if (g_webview) g_webview->PostWebMessageAsJson(message.c_str());
        LogToFrontend("[Latency] History cleared.", "info");
    }
    else if (type == "set_device_data_source") {
        if (!g_gamepadManager.AreCrossProtocolAssistsEnabled()) {
            LogToFrontend("[DataSource] Ignored data source switch because protocol auto-binding is unavailable.", "warn");
            DataPipeline::Get().PushDeviceListToFrontend();
            return;
        }

        if (doc.HasMember("source") && doc["source"].IsString()) {
            DataSource ds = StringToDataSource(doc["source"].GetString());
            auto device = g_gamepadManager.GetActiveDevice();
            if (device) {
                if (ds == DataSource::XInput && device->GetResolvedXInputIndex() < 0) {
                    LogToFrontend("[DataSource] Ignored XInput switch because the active logical device has no paired XInput slot.", "warn");
                    return;
                }
                device->SetDataSource(ds);
                char msg[128];
                snprintf(msg, sizeof(msg), "[DataSource] Device '%s' switched to: %s",
                         device->GetName().c_str(), DataSourceToString(ds));
                LogToFrontend(msg, "info");

                DataPipeline::Get().PushDeviceListToFrontend();
            }
        }
    }
}

void IpcRouter::HandleSettingsMessage(const std::string& type, const Document& doc, const std::wstring& message) {
    if (type == "set_push_interval") {
        if (doc.HasMember("intervalMs") && doc["intervalMs"].IsInt()) {
            int requested = doc["intervalMs"].GetInt();
            if (requested == 0) {
                DataPipeline::Get().SetRealtimePush(true);
                SetHighResTimer(true);
                KillTimer(g_hwnd, TIMER_ID_FLUSH);
                SetTimer(g_hwnd, TIMER_ID_FLUSH, TIMER_INTERVAL_MS, nullptr);
            } else {
                static const int kValidIntervals[] = { 1, 2, 4, 8 };
                bool valid = false;
                for (int v : kValidIntervals) if (requested == v) { valid = true; break; }
                if (!valid) requested = 8;
                DataPipeline::Get().SetRealtimePush(false);
                g_currentTimerIntervalMs = (UINT)requested;
                // SetTimer 低于系统节拍（约 15.6ms）的间隔会被 Windows 静默抬高，
                // 因此 8/4/2/1ms 都必须持有 1ms 计时精度，否则"8ms"实际只有 64 次/秒。
                SetHighResTimer(true);
                KillTimer(g_hwnd, TIMER_ID_FLUSH);
                SetTimer(g_hwnd, TIMER_ID_FLUSH, g_currentTimerIntervalMs, nullptr);
            }
        }
    }
    else if (type == "get_overlay_info") {
        std::string resp = "{\"type\":\"overlay_info\",\"port\":" + std::to_string(g_overlayServer.GetPort()) +
                           ",\"running\":" + (g_overlayServer.IsRunning() ? "true" : "false") + "}";
        PostJson(resp);
    }
    else if (type == "set_overlay_server") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            bool enable = doc["enabled"].GetBool();
            bool settingsChanged = false;
            if (doc.HasMember("port") && doc["port"].IsInt()) {
                int port = doc["port"].GetInt();
                if (port >= 1024 && port <= 65535 && port != SettingsManager::Get().overlayPort) {
                    SettingsManager::Get().overlayPort = port;
                    settingsChanged = true;
                    if (g_overlayServer.IsRunning()) { g_overlayServer.Stop(); enable = true; }
                }
            }
            if (enable && !g_overlayServer.IsRunning()) {
                int actualPort = g_overlayServer.Start(SettingsManager::Get().overlayPort);
                if (actualPort > 0) {
                    settingsChanged = settingsChanged || actualPort != SettingsManager::Get().overlayPort;
                    SettingsManager::Get().overlayPort = actualPort;
                    LogToFrontend("[Overlay] Server started on http://localhost:" + std::to_string(actualPort) + "/#overlay", "info");
                }
            } else if (!enable && g_overlayServer.IsRunning()) {
                if (g_desktopOverlayWindowManager.HasOverlays()) {
                    LogToFrontend("[Overlay] Desktop overlay windows are active; keeping OverlayServer running.", "info");
                } else {
                    g_overlayServer.Stop();
                    LogToFrontend("[Overlay] Server stopped.", "info");
                }
            }
            if (settingsChanged) {
                SettingsManager::Get().SaveToFile();
            }
        }
        HandleSettingsMessage("get_overlay_info", doc, message);
    }
    else if (type == "list_desktop_overlays") {
        PostJson(g_desktopOverlayWindowManager.BuildOverlayListJson());
    }
    else if (type == "create_desktop_overlay") {
        if (doc.HasMember("templateId") && doc["templateId"].IsString()) {
            std::optional<std::string> route;
            if (doc.HasMember("route") && doc["route"].IsString()) {
                route = std::string(doc["route"].GetString());
            }
            g_desktopOverlayWindowManager.CreateOverlay(doc["templateId"].GetString(), route);
        }
        PostJson(g_desktopOverlayWindowManager.BuildOverlayListJson("desktop_overlay_state_changed"));
        HandleSettingsMessage("get_overlay_info", doc, message);
    }
    else if (type == "update_desktop_overlay") {
        if (doc.HasMember("id") && doc["id"].IsString()) {
            const std::string id = doc["id"].GetString();
            std::optional<std::string> templateId;
            std::optional<std::string> route;

            if (doc.HasMember("templateId") && doc["templateId"].IsString()) {
                templateId = std::string(doc["templateId"].GetString());
            }
            if (doc.HasMember("route") && doc["route"].IsString()) {
                route = std::string(doc["route"].GetString());
            }

            g_desktopOverlayWindowManager.UpdateOverlay(id, templateId, route);
        }
        PostJson(g_desktopOverlayWindowManager.BuildOverlayListJson("desktop_overlay_state_changed"));
        HandleSettingsMessage("get_overlay_info", doc, message);
    }
    else if (type == "delete_desktop_overlay") {
        if (doc.HasMember("id") && doc["id"].IsString()) {
            g_desktopOverlayWindowManager.DeleteOverlay(doc["id"].GetString());
        }
        PostJson(g_desktopOverlayWindowManager.BuildOverlayListJson("desktop_overlay_state_changed"));
        HandleSettingsMessage("get_overlay_info", doc, message);
    }
    else if (type == "desktop_overlay_scale_step") {
        if (doc.HasMember("id") && doc["id"].IsString()) {
            const int direction =
                doc.HasMember("direction") && doc["direction"].IsInt()
                    ? doc["direction"].GetInt()
                    : 0;
            g_desktopOverlayWindowManager.ScaleOverlayByStep(doc["id"].GetString(), direction);
        }
        PostJson(g_desktopOverlayWindowManager.BuildOverlayListJson("desktop_overlay_state_changed"));
    }
    else if (type == "desktop_overlay_apply_scale") {
        if (doc.HasMember("id") && doc["id"].IsString() &&
            doc.HasMember("scale") && doc["scale"].IsNumber()) {
            g_desktopOverlayWindowManager.ApplyOverlayScale(
                doc["id"].GetString(),
                static_cast<float>(doc["scale"].GetDouble()));
        }
        PostJson(g_desktopOverlayWindowManager.BuildOverlayListJson("desktop_overlay_state_changed"));
    }
    else if (type == "set_desktop_overlay_edit_mode") {
        const bool editing = doc.HasMember("editing") && doc["editing"].IsBool() && doc["editing"].GetBool();
        g_desktopOverlayWindowManager.SetEditMode(editing);
        PostJson(g_desktopOverlayWindowManager.BuildOverlayListJson("desktop_overlay_state_changed"));
    }
    else if (type == "get_steam_status") {
        DataPipeline::Get().PostSteamStatus();
    }
    else if (type == "update_overlay_theme") {
        if (doc.HasMember("theme") && doc["theme"].IsString()) g_overlayServer.SetTheme(doc["theme"].GetString());
    }
    else if (type == "update_overlay_settings") {
        if (doc.HasMember("maxPoints") && doc["maxPoints"].IsInt()) g_overlayServer.SetMaxPoints(doc["maxPoints"].GetInt());
    }
    else if (type == "update_overlay_styles") {
        if (doc.HasMember("styles") && doc["styles"].IsString()) g_overlayServer.SetStyles(doc["styles"].GetString());
    }
    else if (type == "update_overlay_visualizer_layout") {
        if (doc.HasMember("layout") && doc["layout"].IsString()) g_overlayServer.SetVisualizerLayout(doc["layout"].GetString());
    }
    else if (type == "set_auto_check_update") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            const bool enabled = doc["enabled"].GetBool();
            if (SettingsManager::Get().autoCheckUpdate != enabled) {
                SettingsManager::Get().autoCheckUpdate = enabled;
                SettingsManager::Get().SaveToFile();
            }
        }
    }
    else if (type == "set_background_push") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            const bool enabled = doc["enabled"].GetBool();
            if (SettingsManager::Get().backgroundPushEnabled != enabled) {
                SettingsManager::Get().backgroundPushEnabled = enabled;
                SettingsManager::Get().SaveToFile();
            }
        }
    }
    else if (type == "set_minimize_to_tray") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            const bool enabled = doc["enabled"].GetBool();
            if (SettingsManager::Get().minimizeToTrayEnabled != enabled) {
                SettingsManager::Get().minimizeToTrayEnabled = enabled;
                SettingsManager::Get().SaveToFile();
            }
        }
    }
    else if (type == "set_unified_device_recognition") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            bool enabled = doc["enabled"].GetBool();
            SettingsManager::Get().unifiedDeviceRecognitionEnabled = enabled;
            SettingsManager::Get().SaveToFile();
            DataPipeline::Get().StopAllVibration();
            g_gamepadManager.SetUnifiedDeviceRecognitionEnabled(enabled);
            LogToFrontend(std::string("[DeviceRecognition] Unified recognition: ") + (enabled ? "ON" : "OFF"), "info");
            DataPipeline::Get().PushDeviceListToFrontend();
        }
    }
    else if (type == "get_device_filter_state" ||
             type == "add_device_filter_rule" ||
             type == "remove_device_filter_rule" ||
             type == "toggle_device_filter_rule" ||
             type == "update_device_filter_rule") {
        bool mutated = false;
        std::string mutationResult = "none";
        if (type == "add_device_filter_rule" && doc.HasMember("rule")) {
            DeviceFilterRule rule;
            if (DeviceFilter::DeserializeRuleFromJson(doc["rule"], rule)) {
                auto rules = SettingsManager::Get().GetDeviceFilterRules();
                bool replaced = false;
                for (auto& existing : rules) {
                    if (existing.id == rule.id) {
                        existing = rule;
                        replaced = true;
                        break;
                    }
                }
                if (!replaced) rules.push_back(std::move(rule));
                SettingsManager::Get().SetDeviceFilterRules(std::move(rules));
                mutated = true;
                mutationResult = replaced ? "updated" : "added";
            }
        }
        else if (type == "remove_device_filter_rule" && doc.HasMember("id") && doc["id"].IsString()) {
            const std::string targetId = doc["id"].GetString();
            auto rules = SettingsManager::Get().GetDeviceFilterRules();
            const size_t before = rules.size();
            rules.erase(std::remove_if(rules.begin(), rules.end(),
                [&](const DeviceFilterRule& r) { return r.id == targetId; }), rules.end());
            if (rules.size() != before) {
                SettingsManager::Get().SetDeviceFilterRules(std::move(rules));
                mutated = true;
                mutationResult = "removed";
            }
        }
        else if (type == "toggle_device_filter_rule" &&
                 doc.HasMember("id") && doc["id"].IsString() &&
                 doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            const std::string targetId = doc["id"].GetString();
            const bool enabled = doc["enabled"].GetBool();
            auto rules = SettingsManager::Get().GetDeviceFilterRules();
            for (auto& r : rules) {
                if (r.id == targetId && r.enabled != enabled) {
                    r.enabled = enabled;
                    mutated = true;
                    mutationResult = "toggled";
                    break;
                }
            }
            if (mutated) {
                SettingsManager::Get().SetDeviceFilterRules(std::move(rules));
            }
        }
        else if (type == "update_device_filter_rule" &&
                 doc.HasMember("id") && doc["id"].IsString() &&
                 doc.HasMember("label") && doc["label"].IsString()) {
            const std::string targetId = doc["id"].GetString();
            std::string nextLabel = doc["label"].GetString();
            // 去除首尾空白
            const size_t start = nextLabel.find_first_not_of(" \t\r\n");
            const size_t end = nextLabel.find_last_not_of(" \t\r\n");
            if (start != std::string::npos && end != std::string::npos) {
                nextLabel = nextLabel.substr(start, end - start + 1);
                auto rules = SettingsManager::Get().GetDeviceFilterRules();
                bool updated = false;
                for (auto& r : rules) {
                    if (r.id == targetId && r.label != nextLabel) {
                        r.label = nextLabel;
                        updated = true;
                        break;
                    }
                }
                if (updated) {
                    SettingsManager::Get().SetDeviceFilterRules(std::move(rules));
                    mutationResult = "renamed";
                }
            }
        }

        if (mutated) {
            DataPipeline::Get().StopAllVibration();
            g_gamepadManager.ReloadDeviceFilterRules();
            DataPipeline::Get().PushDeviceListToFrontend();
        }

        auto state = g_gamepadManager.GetDeviceFilterStateSnapshot();
        const std::string selectedDeviceId = g_gamepadManager.GetSelectedDeviceId();
        Document resp;
        resp.SetObject();
        auto& a = resp.GetAllocator();
        resp.AddMember("type", "device_filter_state", a);
        resp.AddMember("mutationResult", Value(mutationResult.c_str(), a), a);
        resp.AddMember("selectedDeviceId", Value(selectedDeviceId.c_str(), a), a);

        auto serializeTreeInfo = [&](const DeviceTreeInfo& tree) {
            Value obj(kObjectType);
            obj.AddMember("vendorId", tree.vendorId, a);
            obj.AddMember("productId", tree.productId, a);
            obj.AddMember("usagePage", tree.usagePage, a);
            obj.AddMember("usage", tree.usage, a);
            obj.AddMember("instanceId", Value(tree.instanceId.c_str(), a), a);
            obj.AddMember("containerId", Value(tree.containerIdStr.c_str(), a), a);
            obj.AddMember("service", Value(tree.service.c_str(), a), a);
            obj.AddMember("hardwareId", Value(tree.hardwareId.c_str(), a), a);
            obj.AddMember("description", Value(tree.description.c_str(), a), a);
            Value ancestorsArr(kArrayType);
            for (const auto& anc : tree.ancestors) {
                Value ancObj(kObjectType);
                ancObj.AddMember("instanceId", Value(anc.instanceId.c_str(), a), a);
                ancObj.AddMember("service", Value(anc.service.c_str(), a), a);
                ancObj.AddMember("description", Value(anc.description.c_str(), a), a);
                ancestorsArr.PushBack(ancObj, a);
            }
            obj.AddMember("ancestors", ancestorsArr, a);
            return obj;
        };

        Value rulesArr(kArrayType);
        for (const auto& rule : state.rules) {
            Value item;
            DeviceFilter::SerializeRuleToJson(rule, item, a);
            rulesArr.PushBack(item, a);
        }
        resp.AddMember("rules", rulesArr, a);

        Value activeArr(kArrayType);
        for (const auto& dev : state.activeDevices) {
            Value item(kObjectType);
            item.AddMember("id", Value(dev.id.c_str(), a), a);
            item.AddMember("name", Value(dev.name.c_str(), a), a);
            item.AddMember("protocol", Value(dev.protocol.c_str(), a), a);
            item.AddMember("treeInfo", serializeTreeInfo(dev.treeInfo), a);
            activeArr.PushBack(item, a);
        }
        resp.AddMember("activeDevices", activeArr, a);

        Value blockedArr(kArrayType);
        for (const auto& dev : state.blockedDevices) {
            Value item(kObjectType);
            item.AddMember("protocol", Value(dev.protocol.c_str(), a), a);
            item.AddMember("name", Value(dev.displayName.c_str(), a), a);
            item.AddMember("matchedRuleId", Value(dev.matchedRuleId.c_str(), a), a);
            item.AddMember("blockReason", Value(dev.blockReason.c_str(), a), a);
            item.AddMember("propagateToContainer", dev.propagateToContainer, a);
            item.AddMember("treeInfo", serializeTreeInfo(dev.treeInfo), a);
            blockedArr.PushBack(item, a);
        }
        resp.AddMember("blockedDevices", blockedArr, a);

        StringBuffer sb;
        Writer<StringBuffer> w(sb);
        resp.Accept(w);
        PostJson(sb.GetString());
    }
    else if (type == "set_report_window") {
        if (doc.HasMember("samples") && doc["samples"].IsInt()) GamepadHID::SetReportWindow((size_t)doc["samples"].GetInt());
    }
    else if (type == "set_latency_algorithm") {
        if (doc.HasMember("algorithm") && doc["algorithm"].IsString()) {
            std::string algoStr = doc["algorithm"].GetString();
            LatencyAlgorithm algo = (algoStr == "decent") ? LatencyAlgorithm::Decent : LatencyAlgorithm::Legacy;
            DataPipeline::Get().SetLatencyAlgorithm(algo);
            
            SettingsManager::Get().latencyAlgorithm = (int)algo;
            SettingsManager::Get().SaveToFile();

            LogToFrontend(std::string("[Stats] Algorithm switched to ") + algoStr, "info");
        }
    }
    else if (type == "set_calculation_method") {
        if (doc.HasMember("method") && doc["method"].IsString()) GamepadHID::SetUseMedianCalculation(std::string(doc["method"].GetString()) == "median");
    }
    else if (type == "set_acquisition_mode") {
        if (doc.HasMember("mode") && doc["mode"].IsString()) {
            std::string mode = doc["mode"].GetString();
            if (mode == "stats_only") {
                g_gamepadManager.SetStatsOnlyMode(true);
                g_gamepadManager.SetDirectHIDMode(true);
                LogToFrontend("[AcquisitionMode] Switched to stats-only (lightweight)", "info");
            } else {
                if (g_gamepadManager.IsStatsOnlyMode()) {
                    g_gamepadManager.SetStatsOnlyMode(false);
                }
                g_gamepadManager.SetDirectHIDMode(mode == "direct_hid");
                LogToFrontend(std::string("[AcquisitionMode] Switched to ") + mode, "info");
            }
        }
    }
    else if (type == "set_steaminput_mode") {
#ifdef CM_STEAM_BUILD
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            bool enabled = doc["enabled"].GetBool();
            DataPipeline::Get().SetSteamInputDataMode(enabled);
            LogToFrontend(std::string("[SteamInput] Data mode: ") +
                (enabled ? "SteamInput" : "HID/XInput"), "info");
        }
#endif
    }
    else if (type == "set_gameinput_report_interval") {
        if (doc.HasMember("intervalUs") && doc["intervalUs"].IsInt()) {
            uint32_t intervalUs = (uint32_t)doc["intervalUs"].GetInt();
            // 限制范围：10us (100kHz) 到 10000us (100Hz)
            if (intervalUs < 10) intervalUs = 10;
            if (intervalUs > 10000) intervalUs = 10000;

            DataPipeline::Get().SetGameInputPollingInterval(intervalUs);

            double freqHz = 1000000.0 / intervalUs;
            LogToFrontend("[ExtendedInput] Polling interval set to " + std::to_string(intervalUs) +
                         "us (~" + std::to_string((int)freqHz) + "Hz)", "info");
        }
    }
    else if (type == "set_gameinput_acquisition_mode") {
        if (doc.HasMember("mode") && doc["mode"].IsString()) {
            std::string mode = doc["mode"].GetString();
            ProviderAcquisitionMode acqMode = (mode == "callback")
                ? ProviderAcquisitionMode::Callback
                : ProviderAcquisitionMode::Polling;
            DataPipeline::Get().SetGameInputAcquisitionMode(acqMode);
            LogToFrontend("[GameInput] Acquisition mode set to: " + mode, "info");
        }
    }
    else if (type == "set_gameinput_stats_only_mode") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            bool enabled = doc["enabled"].GetBool();
            DataPipeline::Get().SetGameInputStatsOnlyMode(enabled);
            LogToFrontend(std::string("[GameInput] Stats-only mode: ") + (enabled ? "ON" : "OFF"), "info");
        }
    }
    else if (type == "set_gameinput_stats_only_raw_latency") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            bool enabled = doc["enabled"].GetBool();
            DataPipeline::Get().SetGameInputStatsOnlyRawLatency(enabled);
            LogToFrontend(std::string("[GameInput] Raw latency recording: ") + (enabled ? "ON" : "OFF"), "info");
        }
    }
    else if (type == "set_stats_only_raw_latency") {
        if (doc.HasMember("enabled") && doc["enabled"].IsBool()) {
            bool enabled = doc["enabled"].GetBool();
            DataPipeline::Get().SetActiveSourceRawLatency(enabled);
            LogToFrontend(std::string("[Latency] Active-source raw latency recording: ") + (enabled ? "ON" : "OFF"), "info");
        }
    }
}

void IpcRouter::HandleDatabaseMessage(const std::string& type, const Document& doc, const std::wstring& message) {
    if (type == "save_settings") {
        if (doc.HasMember("data") && doc["data"].IsString()) {
            std::string utf8 = doc["data"].GetString();
            // 使用 SaveFrontendSettings 保留后端私有字段（如 gyro_bias）
            SettingsManager::Get().SaveFrontendSettings(utf8);
        }
    }
    else if (type == "load_settings") {
        const std::string contents = SettingsManager::Get().LoadFrontendSettings();
        Document response;
        response.SetObject();
        auto& allocator = response.GetAllocator();
        response.AddMember("type", "settings_data", allocator);
        response.AddMember("data", Value(contents.c_str(), static_cast<SizeType>(contents.size()), allocator), allocator);
        StringBuffer buffer;
        Writer<StringBuffer> writer(buffer);
        response.Accept(writer);
        PostJson(buffer.GetString());
    }
    else if (type == "save_user_device") {
        if (doc.HasMember("vid") && doc["vid"].IsString() && doc.HasMember("pid") && doc["pid"].IsString()) {
            std::string vidStr = doc["vid"].GetString();
            std::string pidStr = doc["pid"].GetString();
            uint16_t vid = (uint16_t)std::stoul(vidStr, nullptr, 16);
            uint16_t pid = (uint16_t)std::stoul(pidStr, nullptr, 16);
            DeviceDatabase::Instance().SaveUserEntry(vid, pid, doc["name"].GetString(), doc["layout"].GetString());
            auto active = g_gamepadManager.GetActiveDevice();
            if (active) active->RefreshDbLookup();
            Document r; r.SetObject(); auto& a = r.GetAllocator();
            r.AddMember("type", "user_device_saved", a);
            r.AddMember("success", true, a);
            r.AddMember("vid", Value(vidStr.c_str(), a), a);
            r.AddMember("pid", Value(pidStr.c_str(), a), a);
            StringBuffer sb; Writer<StringBuffer> w(sb); r.Accept(w);
            PostJson(sb.GetString());
        }
    }
    else if (type == "delete_user_device") {
        if (doc.HasMember("vid") && doc["vid"].IsString() && doc.HasMember("pid") && doc["pid"].IsString()) {
            std::string vidStr = doc["vid"].GetString();
            std::string pidStr = doc["pid"].GetString();
            uint16_t vid = (uint16_t)std::stoul(vidStr, nullptr, 16);
            uint16_t pid = (uint16_t)std::stoul(pidStr, nullptr, 16);
            DeviceDatabase::Instance().DeleteUserEntry(vid, pid);
            auto active = g_gamepadManager.GetActiveDevice();
            if (active) active->RefreshDbLookup();
            Document r; r.SetObject(); auto& a = r.GetAllocator();
            r.AddMember("type", "user_device_deleted", a);
            r.AddMember("success", true, a);
            r.AddMember("vid", Value(vidStr.c_str(), a), a);
            r.AddMember("pid", Value(pidStr.c_str(), a), a);
            StringBuffer sb; Writer<StringBuffer> w(sb); r.Accept(w);
            PostJson(sb.GetString());
        }
    }
    else if (type == "get_user_device") {
        if (doc.HasMember("vid") && doc["vid"].IsString() && doc.HasMember("pid") && doc["pid"].IsString()) {
            std::string vidStr = doc["vid"].GetString();
            std::string pidStr = doc["pid"].GetString();
            uint16_t vid = (uint16_t)std::stoul(vidStr, nullptr, 16);
            uint16_t pid = (uint16_t)std::stoul(pidStr, nullptr, 16);
            auto entry = DeviceDatabase::Instance().GetUserEntry(vid, pid);
            Document r; r.SetObject(); auto& a = r.GetAllocator();
            r.AddMember("type", "user_device_result", a);
            r.AddMember("vid", Value(vidStr.c_str(), a), a);
            r.AddMember("pid", Value(pidStr.c_str(), a), a);
            r.AddMember("exists", entry.has_value(), a);
            if (entry.has_value()) {
                r.AddMember("name", Value(entry->name.c_str(), a), a);
                r.AddMember("layout", Value(entry->layout.c_str(), a), a);
            }
            auto active = g_gamepadManager.GetActiveDevice();
            if (active) r.AddMember("driver_name", Value(active->GetDriverName().c_str(), a), a);
            StringBuffer buf; Writer<StringBuffer> w(buf); r.Accept(w); PostJson(buf.GetString());
        }
    }
}

std::string IpcRouter::WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    std::string result(sz, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), result.data(), sz, nullptr, nullptr);
    return result;
}
