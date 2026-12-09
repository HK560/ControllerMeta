#include "tools/ToolWindowManager.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include "AppHost.h"
#include "SettingsManager.h"
#include "Utils.h"
#include "tools/ToolRegistry.h"
#include "tools/ToolWindow.h"

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;
using Microsoft::WRL::ComPtr;

namespace {

std::string WideToUtf8Local(const std::wstring& s) {
    if (s.empty()) {
        return {};
    }
    const int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(sizeNeeded), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), sizeNeeded, nullptr, nullptr);
    return out;
}

std::string BuildThemeUpdateJson(bool isDark) {
    Document doc;
    doc.SetObject();
    auto& a = doc.GetAllocator();
    doc.AddMember("type", "theme_update", a);

    Value uiSync(kObjectType);
    uiSync.AddMember("theme", Value(isDark ? "dark" : "light", a), a);
    doc.AddMember("ui_sync", uiSync, a);

    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    doc.Accept(writer);
    return buf.GetString();
}

uint32_t ParseSubscriptionArray(const Value& arr) {
    uint32_t mask = kToolSubNone;
    if (!arr.IsArray()) {
        return mask;
    }
    for (const auto& item : arr.GetArray()) {
        if (!item.IsString()) {
            continue;
        }
        const std::string name = item.GetString();
        if (name == "device_list") {
            mask |= kToolSubDeviceList;
        } else if (name == "gamepad_stream") {
            mask |= kToolSubGamepadStream;
        } else if (name == "hid_raw") {
            mask |= kToolSubHidRaw;
        }
    }
    return mask;
}

} // namespace

ToolWindowManager& ToolWindowManager::Get() {
    static ToolWindowManager instance;
    return instance;
}

void ToolWindowManager::Initialize(HINSTANCE instance,
                                   HWND mainHwnd,
                                   DWORD uiThreadId,
                                   ComPtr<ICoreWebView2Environment> sharedEnv,
                                   const std::wstring& frontendAssetsDir,
                                   const std::wstring& baseUrl) {
    m_instance = instance;
    m_mainHwnd = mainHwnd;
    m_uiThreadId = uiThreadId;
    m_sharedEnv = std::move(sharedEnv);
    m_frontendAssetsDir = frontendAssetsDir;
    m_baseUrl = baseUrl;
    ToolRegistry::Get().RegisterBuiltInTools();
}

bool ToolWindowManager::OpenTool(const std::string& toolId) {
    ToolRegistry::Get().RegisterBuiltInTools();
    const ToolDescriptor* desc = ToolRegistry::Get().FindDescriptor(toolId);
    if (!desc) {
        AppHost::Get().LogToFrontend("[ToolWindowManager] Unknown toolId rejected: " + toolId, "warn");
        return false;
    }

    if (!m_sharedEnv) {
        AppHost::Get().LogToFrontend("[ToolWindowManager] Shared WebView2 environment is not ready.", "error");
        return false;
    }

    // 单实例工具再次点击时直接激活置前
    if (desc->singleton) {
        if (ToolWindow* existing = FindFirstWindowByToolId(toolId)) {
            existing->Activate();
            return true;
        }
    }

    const std::string windowId = NextWindowId();
    const std::wstring url = BuildToolUrl(toolId, windowId);

    // 按主窗口所在显示器 DPI 缩放逻辑客户区尺寸、补齐系统标题栏与边框并钳制到工作区
    UINT dpi = 96;
    if (m_mainHwnd) {
        dpi = GetDpiForWindow(m_mainHwnd);
    }
    if (dpi == 0) {
        if (const HDC hdc = GetDC(nullptr)) {
            dpi = static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSX));
            ReleaseDC(nullptr, hdc);
        }
    }
    if (dpi == 0) {
        dpi = 96;
    }

    const float dpiScale = static_cast<float>(dpi) / 96.0f;
    RECT outerRect{
        0,
        0,
        std::max(1, static_cast<int>(std::lround(desc->defaultWidth * dpiScale))),
        std::max(1, static_cast<int>(std::lround(desc->defaultHeight * dpiScale)))
    };
    using PFN_AdjustWindowRectExForDpi = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static auto pfnAdjustForDpi = reinterpret_cast<PFN_AdjustWindowRectExForDpi>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
    if (pfnAdjustForDpi) {
        pfnAdjustForDpi(&outerRect, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    } else {
        AdjustWindowRectEx(&outerRect, WS_OVERLAPPEDWINDOW, FALSE, 0);
    }

    int windowW = outerRect.right - outerRect.left;
    int windowH = outerRect.bottom - outerRect.top;

    // 相对主窗口居中并按打开窗口数量错位偏移，避免多窗口完全重叠
    int x = CW_USEDEFAULT;
    int y = CW_USEDEFAULT;
    RECT mainRect{};
    if (m_mainHwnd && GetWindowRect(m_mainHwnd, &mainRect)) {
        const int offset = static_cast<int>(std::lround(static_cast<int>(m_windows.size()) * 28 * dpiScale));
        x = (mainRect.left + mainRect.right - windowW) / 2 + offset;
        y = (mainRect.top + mainRect.bottom - windowH) / 2 + offset;

        if (HMONITOR monitor = MonitorFromWindow(m_mainHwnd, MONITOR_DEFAULTTONEAREST)) {
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(monitor, &mi)) {
                const RECT& work = mi.rcWork;
                windowW = std::min<int>(windowW, work.right - work.left);
                windowH = std::min<int>(windowH, work.bottom - work.top);
                x = std::clamp<int>(x, work.left, std::max<int>(work.left, work.right - windowW));
                y = std::clamp<int>(y, work.top, std::max<int>(work.top, work.bottom - windowH));
            }
        }
    }

    auto window = std::make_unique<ToolWindow>();
    const bool ok = window->Create(
        m_instance,
        m_sharedEnv,
        *desc,
        windowId,
        url,
        m_frontendAssetsDir,
        x,
        y,
        windowW,
        windowH,
        SettingsManager::Get().IsDarkTheme(),
        [this](const std::string& winId, const std::string& tid, const std::wstring& msg) {
            HandleToolMessage(winId, tid, msg);
        },
        [this](const std::string& winId) {
            HandleWindowDestroyed(winId);
        });

    if (!ok) {
        return false;
    }

    m_windows.push_back(std::move(window));
    if (IToolBackend* backend = ToolRegistry::Get().FindBackend(toolId)) {
        backend->OnWindowOpened(windowId);
    }
    NotifyMainWindowOpenTools();
    return true;
}

bool ToolWindowManager::CloseTool(const std::string& toolId) {
    bool closedAny = false;
    // 拷贝待关闭的 HWND/指针列表，避免 Close() 触发回调修改容器
    std::vector<ToolWindow*> targets;
    for (auto& w : m_windows) {
        if (w && w->GetToolId() == toolId) {
            targets.push_back(w.get());
        }
    }
    for (ToolWindow* target : targets) {
        target->Close();
        closedAny = true;
    }
    return closedAny;
}

void ToolWindowManager::NotifyMainWindowOpenTools() const {
    Document doc;
    doc.SetObject();
    auto& a = doc.GetAllocator();
    doc.AddMember("type", "tool_windows_changed", a);

    Value ids(kArrayType);
    std::unordered_set<std::string> uniqueIds;
    for (const auto& w : m_windows) {
        if (!w || !w->GetHwnd()) {
            continue;
        }
        if (uniqueIds.insert(w->GetToolId()).second) {
            ids.PushBack(Value(w->GetToolId().c_str(), a), a);
        }
    }
    doc.AddMember("openToolIds", ids, a);

    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    doc.Accept(writer);
    AppHost::Get().PostJson(buf.GetString());
}

void ToolWindowManager::HandleToolMessage(const std::string& windowId,
                                          const std::string& toolId,
                                          const std::wstring& message) {
    const std::string utf8 = WideToUtf8Local(message);
    Document doc;
    doc.Parse(utf8.c_str());
    if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("type") || !doc["type"].IsString()) {
        return;
    }

    const std::string type = doc["type"].GetString();
    ToolWindow* window = FindWindowById(windowId);
    if (!window) {
        return;
    }

    // 严格隔离的 Surface::ToolWindow 白名单路由
    if (type == "tool_window_ready") {
        if (doc.HasMember("subscriptions")) {
            window->SetSubscriptions(ParseSubscriptionArray(doc["subscriptions"]));
            RecomputeSubscriptionMask();
        }
        SendInitialSyncToWindow(*window);
        return;
    }

    if (type == "tool_update_subscriptions") {
        if (doc.HasMember("subscriptions")) {
            window->SetSubscriptions(ParseSubscriptionArray(doc["subscriptions"]));
            RecomputeSubscriptionMask();
        }
        return;
    }

    if (type == "tool_request") {
        // 防跨工具越权：消息中的 toolId 必须与窗口自身绑定的 toolId 一致
        if (doc.HasMember("toolId") && doc["toolId"].IsString() && doc["toolId"].GetString() != toolId) {
            return;
        }
        if (!doc.HasMember("requestId") || !doc["requestId"].IsString() ||
            !doc.HasMember("action") || !doc["action"].IsString()) {
            return;
        }

        const std::string requestId = doc["requestId"].GetString();
        const std::string action = doc["action"].GetString();
        IToolBackend* backend = ToolRegistry::Get().FindBackend(toolId);
        if (!backend) {
            SendToolResponse(windowId, toolId, requestId, false, "{}", "backend_not_registered");
            return;
        }

        ToolRequestContext ctx;
        ctx.windowId = windowId;
        ctx.toolId = toolId;
        ctx.requestId = requestId;
        ctx.action = action;
        ctx.reply = [this, windowId, toolId, requestId](bool ok, const std::string& dataJson, const std::string& error) {
            PostToUiThread([this, windowId, toolId, requestId, ok, dataJson, error]() {
                SendToolResponse(windowId, toolId, requestId, ok, dataJson, error);
            });
        };

        static const Value kEmptyObj(kObjectType);
        const Value& payload = doc.HasMember("payload") ? doc["payload"] : kEmptyObj;
        backend->HandleRequest(ctx, payload);
        return;
    }

    // 其他所有主窗口特权消息（exit_app / clear_app_data / update 等）一律静默拒绝
}

void ToolWindowManager::BroadcastTheme(bool isDark) {
    const std::string themeUpdateJson = BuildThemeUpdateJson(isDark);
    for (auto& w : m_windows) {
        if (!w || !w->GetHwnd()) {
            continue;
        }
        w->ApplyDarkTheme(isDark);
        w->PostJson(themeUpdateJson);
    }
}

void ToolWindowManager::BroadcastDeviceList(const std::string& deviceListJson) {
    m_lastDeviceListJson = deviceListJson;
    if ((m_activeSubscriptionMask.load(std::memory_order_acquire) & kToolSubDeviceList) != 0) {
        for (auto& w : m_windows) {
            if (w && w->GetHwnd() && (w->GetSubscriptions() & kToolSubDeviceList) != 0) {
                w->PostJson(deviceListJson);
            }
        }
    }

    // 通知当前已打开工具的后端处理器刷新设备状态
    std::unordered_set<std::string> notified;
    for (const auto& w : m_windows) {
        if (!w || !w->GetHwnd()) {
            continue;
        }
        if (notified.insert(w->GetToolId()).second) {
            if (IToolBackend* backend = ToolRegistry::Get().FindBackend(w->GetToolId())) {
                backend->OnDeviceListChanged();
            }
        }
    }
}

void ToolWindowManager::BroadcastGamepadData(const std::string& gamepadDataJson) {
    if (!HasGamepadStreamSubscribers() || gamepadDataJson.empty()) {
        return;
    }
    for (auto& w : m_windows) {
        if (w && w->GetHwnd() && (w->GetSubscriptions() & kToolSubGamepadStream) != 0) {
            w->PostJson(gamepadDataJson);
        }
    }
}

void ToolWindowManager::PostToUiThread(std::function<void()> fn) {
    if (!fn) {
        return;
    }
    if (m_uiThreadId != 0 && GetCurrentThreadId() == m_uiThreadId) {
        fn();
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_uiQueueMutex);
        m_uiQueue.push_back(std::move(fn));
    }
    if (m_mainHwnd) {
        PostMessage(m_mainHwnd, kUiCallbackMessage, 0, 0);
    }
}

void ToolWindowManager::DrainUiCallbacks() {
    std::deque<std::function<void()>> batch;
    {
        std::lock_guard<std::mutex> lock(m_uiQueueMutex);
        batch.swap(m_uiQueue);
    }
    for (auto& fn : batch) {
        if (fn) {
            fn();
        }
    }
}

void ToolWindowManager::Shutdown() {
    auto windows = std::move(m_windows);
    m_windows.clear();
    m_activeSubscriptionMask.store(kToolSubNone, std::memory_order_release);

    for (auto& w : windows) {
        if (w) {
            w->Close();
        }
    }
}

ToolWindow* ToolWindowManager::FindWindowById(const std::string& windowId) {
    for (auto& w : m_windows) {
        if (w && w->GetWindowId() == windowId) {
            return w.get();
        }
    }
    return nullptr;
}

ToolWindow* ToolWindowManager::FindFirstWindowByToolId(const std::string& toolId) {
    for (auto& w : m_windows) {
        if (w && w->GetHwnd() && w->GetToolId() == toolId) {
            return w.get();
        }
    }
    return nullptr;
}

void ToolWindowManager::HandleWindowDestroyed(const std::string& windowId) {
    // 延迟到当前 WndProc 返回后再释放 ToolWindow 对象，避免在消息处理栈内自毁
    PostToUiThread([this, windowId]() {
        auto it = std::find_if(m_windows.begin(), m_windows.end(),
            [&windowId](const std::unique_ptr<ToolWindow>& w) {
                return w && w->GetWindowId() == windowId;
            });
        if (it != m_windows.end()) {
            const std::string toolId = (*it)->GetToolId();
            m_windows.erase(it);
            RecomputeSubscriptionMask();
            if (IToolBackend* backend = ToolRegistry::Get().FindBackend(toolId)) {
                backend->OnWindowClosed(windowId);
            }
            NotifyMainWindowOpenTools();
        }
    });
}

void ToolWindowManager::RecomputeSubscriptionMask() {
    uint32_t combined = kToolSubNone;
    for (const auto& w : m_windows) {
        if (w && w->GetHwnd()) {
            combined |= w->GetSubscriptions();
        }
    }
    m_activeSubscriptionMask.store(combined, std::memory_order_release);
}

void ToolWindowManager::SendToolResponse(const std::string& windowId,
                                         const std::string& toolId,
                                         const std::string& requestId,
                                         bool ok,
                                         const std::string& dataJson,
                                         const std::string& error) {
    ToolWindow* window = FindWindowById(windowId);
    if (!window) {
        return;
    }

    Document doc;
    doc.SetObject();
    auto& a = doc.GetAllocator();
    doc.AddMember("type", "tool_response", a);
    doc.AddMember("toolId", Value(toolId.c_str(), a), a);
    doc.AddMember("requestId", Value(requestId.c_str(), a), a);
    doc.AddMember("ok", ok, a);
    doc.AddMember("error", Value(error.c_str(), a), a);

    Document parsedData;
    if (!dataJson.empty() && !parsedData.Parse(dataJson.c_str()).HasParseError()) {
        Value copied;
        copied.CopyFrom(parsedData, a);
        doc.AddMember("data", copied, a);
    } else {
        doc.AddMember("data", Value(kObjectType), a);
    }

    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    doc.Accept(writer);
    window->PostJson(buf.GetString());
}

void ToolWindowManager::SendInitialSyncToWindow(ToolWindow& window) {
    // 1. 推送当前深浅色主题同步消息（语言与其余外观设置由共享同源 localStorage 读取）
    window.PostJson(BuildThemeUpdateJson(SettingsManager::Get().IsDarkTheme()));

    // 2. 若订阅了设备列表且有缓存快照，立即下发
    if ((window.GetSubscriptions() & kToolSubDeviceList) != 0 && !m_lastDeviceListJson.empty()) {
        window.PostJson(m_lastDeviceListJson);
    }
}

std::wstring ToolWindowManager::BuildToolUrl(const std::string& toolId, const std::string& windowId) const {
    const wchar_t sep = (m_baseUrl.find(L'?') == std::wstring::npos) ? L'?' : L'&';
    return m_baseUrl + sep + L"tool-window=1&tool-id=" + Utf8ToWide(toolId) +
           L"&window-id=" + Utf8ToWide(windowId);
}

std::string ToolWindowManager::NextWindowId() {
    return "tw-" + std::to_string(++m_windowSeq);
}
