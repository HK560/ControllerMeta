#include "tools/ToolWindow.h"

#include <algorithm>
#include <cmath>
#include <dwmapi.h>
#include "AppHost.h"
#include "Utils.h"
#include "resource.h"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {
constexpr wchar_t kToolWindowClassName[] = L"ControllerMeta.ToolWindow";

RECT ComputeOuterSizeForClientDpi(int logicalClientW, int logicalClientH, UINT dpi) {
    const float scale = (dpi > 0) ? (static_cast<float>(dpi) / 96.0f) : 1.0f;
    RECT rc{
        0,
        0,
        std::max(1, static_cast<int>(std::lround(logicalClientW * scale))),
        std::max(1, static_cast<int>(std::lround(logicalClientH * scale)))
    };

    using PFN_AdjustWindowRectExForDpi = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static auto pfnAdjustForDpi = reinterpret_cast<PFN_AdjustWindowRectExForDpi>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi"));
    if (pfnAdjustForDpi && dpi > 0) {
        pfnAdjustForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    } else {
        AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    }
    return rc;
}

void RegisterToolWindowClass(HINSTANCE instance) {
    static bool s_registered = false;
    if (s_registered) {
        return;
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = ToolWindow::WndProcThunk;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(instance, MAKEINTRESOURCE(IDI_APP_ICON));
    wc.hIconSm = LoadIcon(instance, MAKEINTRESOURCE(IDI_APP_ICON));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kToolWindowClassName;
    RegisterClassExW(&wc);
    s_registered = true;
}
} // namespace

ToolWindow::~ToolWindow() {
    Close();
}

bool ToolWindow::Create(HINSTANCE instance,
                        ComPtr<ICoreWebView2Environment> sharedEnv,
                        const ToolDescriptor& descriptor,
                        const std::string& windowId,
                        const std::wstring& initialUrl,
                        const std::wstring& frontendAssetsDir,
                        int x,
                        int y,
                        int width,
                        int height,
                        bool isDarkTheme,
                        MessageCallback onMessage,
                        DestroyCallback onDestroy) {
    if (!sharedEnv) {
        return false;
    }

    m_instance = instance;
    m_sharedEnv = std::move(sharedEnv);
    m_descriptor = descriptor;
    m_windowId = windowId;
    m_initialUrl = initialUrl;
    m_frontendAssetsDir = frontendAssetsDir;
    m_isDarkTheme = isDarkTheme;
    m_onMessage = std::move(onMessage);
    m_onDestroy = std::move(onDestroy);

    RegisterToolWindowClass(instance);

    // 标准可交互桌面窗口，使用原生 Windows 标题栏与独立任务栏入口（hwndParent = nullptr）
    m_hwnd = CreateWindowExW(
        0,
        kToolWindowClassName,
        m_descriptor.defaultTitle.c_str(),
        WS_OVERLAPPEDWINDOW,
        x,
        y,
        width,
        height,
        nullptr,
        nullptr,
        instance,
        this);

    if (!m_hwnd) {
        return false;
    }

    ApplyDarkTheme(m_isDarkTheme);
    ShowWindow(m_hwnd, SW_SHOWNORMAL);
    UpdateWindow(m_hwnd);
    InitializeWebView();
    return true;
}

void ToolWindow::Close() {
    if (!m_hwnd || m_isClosing) {
        return;
    }
    m_isClosing = true;
    DestroyWindow(m_hwnd);
}

void ToolWindow::Activate() {
    if (!m_hwnd) {
        return;
    }
    if (IsIconic(m_hwnd)) {
        ShowWindow(m_hwnd, SW_RESTORE);
    } else {
        ShowWindow(m_hwnd, SW_SHOW);
    }
    SetForegroundWindow(m_hwnd);
}

void ToolWindow::ApplyDarkTheme(bool isDark) {
    m_isDarkTheme = isDark;
    if (!m_hwnd) {
        return;
    }

    BOOL useDark = isDark ? TRUE : FALSE;
    DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));

    if (m_controller) {
        ComPtr<ICoreWebView2Controller2> controller2;
        if (SUCCEEDED(m_controller.As(&controller2)) && controller2) {
            const COREWEBVIEW2_COLOR bgColor = isDark
                ? COREWEBVIEW2_COLOR{ 255, 15, 17, 23 }   // #0f1117
                : COREWEBVIEW2_COLOR{ 255, 248, 250, 252 }; // #f8fafc
            controller2->put_DefaultBackgroundColor(bgColor);
        }
    }
}

void ToolWindow::PostJson(const std::string& json) {
    if (!m_webview || json.empty()) {
        return;
    }
    const std::wstring wide = Utf8ToWide(json);
    m_webview->PostWebMessageAsJson(wide.c_str());
}

LRESULT CALLBACK ToolWindow::WndProcThunk(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = reinterpret_cast<ToolWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    }

    auto* self = reinterpret_cast<ToolWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->WndProc(msg, wParam, lParam);
}

LRESULT ToolWindow::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SIZE:
        ResizeWebView();
        return 0;

    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        if (mmi) {
            const UINT dpi = GetDpiForWindow(m_hwnd);
            const RECT minOuter = ComputeOuterSizeForClientDpi(
                m_descriptor.minWidth, m_descriptor.minHeight, dpi);
            mmi->ptMinTrackSize.x = minOuter.right - minOuter.left;
            mmi->ptMinTrackSize.y = minOuter.bottom - minOuter.top;
        }
        return 0;
    }

    case WM_DPICHANGED: {
        // 跨显示器拖动时按系统建议矩形调整外框，保持一致的逻辑视口尺寸
        const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
        if (suggested) {
            SetWindowPos(
                m_hwnd,
                nullptr,
                suggested->left,
                suggested->top,
                suggested->right - suggested->left,
                suggested->bottom - suggested->top,
                SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    }

    case WM_CLOSE:
        m_isClosing = true;
        DestroyWindow(m_hwnd);
        return 0;

    case WM_DESTROY: {
        if (m_controller) {
            m_controller->Close();
            m_controller.Reset();
        }
        m_webview.Reset();
        m_hwnd = nullptr;
        m_isClosing = false;

        if (m_onDestroy) {
            auto cb = std::move(m_onDestroy);
            cb(m_windowId);
        }
        return 0;
    }

    default:
        break;
    }

    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

void ToolWindow::InitializeWebView() {
    if (!m_sharedEnv || !m_hwnd) {
        return;
    }

    // 复用主窗口的 ICoreWebView2Environment，避免额外拉起完整浏览器进程树
    m_sharedEnv->CreateCoreWebView2Controller(
        m_hwnd,
        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [this](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                if (FAILED(result) || !controller || !m_hwnd) {
                    return result;
                }

                m_controller = controller;
                m_controller->get_CoreWebView2(&m_webview);
                ResizeWebView();
                ApplyDarkTheme(m_isDarkTheme);

                if (!m_webview) {
                    return S_OK;
                }

                ComPtr<ICoreWebView2Settings> settings;
                if (SUCCEEDED(m_webview->get_Settings(&settings)) && settings) {
                    settings->put_AreDefaultContextMenusEnabled(FALSE);
                    settings->put_IsZoomControlEnabled(FALSE);
                    settings->put_AreHostObjectsAllowed(FALSE);
#ifdef NDEBUG
                    settings->put_AreDevToolsEnabled(FALSE);
#endif
                }

                // 安全边界：禁止离开同源白名单的导航
                m_webview->add_NavigationStarting(
                    Callback<ICoreWebView2NavigationStartingEventHandler>(
                        [this](ICoreWebView2* /*sender*/, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                            LPWSTR uriRaw = nullptr;
                            if (FAILED(args->get_Uri(&uriRaw)) || !uriRaw) {
                                return S_OK;
                            }
                            const std::wstring uri(uriRaw);
                            CoTaskMemFree(uriRaw);

                            if (!IsSameOriginAllowingLoopback(uri, m_initialUrl)) {
                                args->put_Cancel(TRUE);
                            }
                            return S_OK;
                        }).Get(),
                    nullptr);

                // 安全边界：禁止工具窗口内弹出额外 WebView 窗口
                m_webview->add_NewWindowRequested(
                    Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                        [](ICoreWebView2* /*sender*/, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                            if (args) {
                                args->put_Handled(TRUE);
                            }
                            return S_OK;
                        }).Get(),
                    nullptr);

                // 监听前端消息：先校验 Source 同源，再交给 ToolWindowManager 隔离路由
                m_webview->add_WebMessageReceived(
                    Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                        [this](ICoreWebView2* /*sender*/, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                            LPWSTR sourceRaw = nullptr;
                            if (FAILED(args->get_Source(&sourceRaw)) || !sourceRaw) {
                                return S_OK;
                            }
                            const std::wstring source(sourceRaw);
                            CoTaskMemFree(sourceRaw);

                            if (!IsSameOriginAllowingLoopback(source, m_initialUrl)) {
                                AppHost::Get().LogToFrontend("[ToolWindow] Dropped IPC from untrusted origin.", "warn");
                                return S_OK;
                            }

                            LPWSTR msgRaw = nullptr;
                            HRESULT hr = args->TryGetWebMessageAsString(&msgRaw);
                            // 兼容前端 ipcSend (postMessage(JSON.stringify(...))) 与 useToolIpc (postMessage(object))
                            if (FAILED(hr)) {
                                hr = args->get_WebMessageAsJson(&msgRaw);
                            }

                            if (SUCCEEDED(hr) && msgRaw) {
                                const std::wstring msg(msgRaw);
                                CoTaskMemFree(msgRaw);
                                if (m_onMessage) {
                                    m_onMessage(m_windowId, m_descriptor.id, msg);
                                }
                            }
                            return S_OK;
                        }).Get(),
                    nullptr);

                // Release 模式下映射虚拟主机到解包后的前端静态资源目录
#ifdef NDEBUG
                if (!m_frontendAssetsDir.empty()) {
                    ComPtr<ICoreWebView2_3> webview3;
                    if (SUCCEEDED(m_webview.As(&webview3)) && webview3) {
                        webview3->SetVirtualHostNameToFolderMapping(
                            L"app.assets",
                            m_frontendAssetsDir.c_str(),
                            COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
                    }
                }
#endif

                m_webview->Navigate(m_initialUrl.c_str());
                return S_OK;
            }).Get());
}

void ToolWindow::ResizeWebView() {
    if (!m_controller || !m_hwnd) {
        return;
    }
    RECT bounds{};
    if (GetClientRect(m_hwnd, &bounds)) {
        m_controller->put_Bounds(bounds);
    }
}
