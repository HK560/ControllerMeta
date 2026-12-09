#include "DesktopOverlayWindow.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <dwmapi.h>
#include <windowsx.h>
#include <wrl.h>
#include <WebView2EnvironmentOptions.h>

#include "DesktopOverlayWindowManager.h"
#include "IpcRouter.h"
#include "OverlayTemplateRegistry.h"
#include "Utils.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {
constexpr wchar_t kDesktopOverlayWindowClass[] = L"ControllerMeta.DesktopOverlayWindow";
constexpr DWORD kBaseWindowStyle = WS_POPUP;
constexpr DWORD kBaseExtendedWindowStyle = WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED;
constexpr float kMinOverlayScale = 0.1f;
constexpr float kMaxOverlayScale = 2.0f;
constexpr float kScaleStep = 0.10f;

int RoundToInt(double value) {
    return static_cast<int>(std::lround(value));
}

void ApplyTransparentFrame(HWND hwnd) {
    if (!hwnd) {
        return;
    }

    const MARGINS margins{ -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);
}

void RegisterDesktopOverlayWindowClass(HINSTANCE instance) {
    static bool s_registered = false;
    if (s_registered) {
        return;
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DesktopOverlayWindow::WndProcThunk;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = kDesktopOverlayWindowClass;
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);
    s_registered = true;
}
}

DesktopOverlayWindow::DesktopOverlayWindow() = default;

DesktopOverlayWindow::~DesktopOverlayWindow() {
    Close();
}

bool DesktopOverlayWindow::Create(HINSTANCE instance,
                                  const std::wstring& webViewUserDataDir,
                                  const DesktopOverlaySettings& initialSettings,
                                  const std::wstring& initialUrl,
                                  DesktopOverlayWindowManager* manager,
                                  bool initialEditMode) {
    m_instance = instance;
    m_webViewUserDataDir = webViewUserDataDir;
    m_settings = initialSettings;
    m_currentUrl = initialUrl;
    m_manager = manager;
    m_editMode = initialEditMode;

    RegisterDesktopOverlayWindowClass(instance);

    m_hwnd = CreateWindowExW(
        kBaseExtendedWindowStyle,
        kDesktopOverlayWindowClass,
        Utf8ToWide(m_settings.id).c_str(),
        kBaseWindowStyle,
        m_settings.x,
        m_settings.y,
        m_settings.width,
        m_settings.height,
        nullptr,
        nullptr,
        instance,
        this);

    if (!m_hwnd) {
        return false;
    }

    ApplyTransparentFrame(m_hwnd);
    SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
    ApplyWindowBounds();
    ApplyInteractiveMode(m_editMode);
    ShowWindow(m_hwnd, SW_SHOWNORMAL);
    UpdateWindow(m_hwnd);
    InitializeWebView();
    return true;
}

void DesktopOverlayWindow::Close() {
    if (!m_hwnd || m_isClosing) {
        return;
    }

    m_isClosing = true;
    DestroyWindow(m_hwnd);
}

void DesktopOverlayWindow::UpdateSettings(const DesktopOverlaySettings& settings, const std::wstring* newUrl) {
    m_settings = settings;
    ApplyWindowBounds();
    ApplyContentScale(ResolveCurrentScale());

    if (newUrl && m_webview) {
        m_currentUrl = *newUrl;
        m_webview->Navigate(m_currentUrl.c_str());
    }
}

void DesktopOverlayWindow::SetEditMode(bool editMode) {
    m_editMode = editMode;
    ApplyInteractiveMode(m_editMode);
    SyncEditModeToWebView();
}

DesktopOverlaySettings DesktopOverlayWindow::Snapshot() const {
    DesktopOverlaySettings snapshot = m_settings;
    if (m_hwnd) {
        RECT rect{};
        if (GetWindowRect(m_hwnd, &rect)) {
            snapshot.x = rect.left;
            snapshot.y = rect.top;
            snapshot.width = rect.right - rect.left;
            snapshot.height = rect.bottom - rect.top;
        }
    }
    return snapshot;
}

bool DesktopOverlayWindow::ScaleByStep(int direction) {
    if (!m_hwnd || direction == 0) {
        return false;
    }

    const SIZE defaultSize = ResolveDefaultSize();
    if (defaultSize.cx <= 0 || defaultSize.cy <= 0) {
        return false;
    }

    const DesktopOverlaySettings current = Snapshot();
    const float currentScale = static_cast<float>(current.width) / static_cast<float>(defaultSize.cx);
    const float nextScale = std::clamp(currentScale + kScaleStep * static_cast<float>(direction), kMinOverlayScale, kMaxOverlayScale);
    return ApplyScale(nextScale);
}

bool DesktopOverlayWindow::ApplyScale(float scale) {
    if (!m_hwnd) {
        return false;
    }

    scale = std::clamp(scale, kMinOverlayScale, kMaxOverlayScale);
    const SIZE defaultSize = ResolveDefaultSize();
    if (defaultSize.cx <= 0 || defaultSize.cy <= 0) {
        return false;
    }

    const DesktopOverlaySettings current = Snapshot();
    const int width = std::max(32, RoundToInt(static_cast<double>(defaultSize.cx) * static_cast<double>(scale)));
    const int height = std::max(32, RoundToInt(static_cast<double>(defaultSize.cy) * static_cast<double>(scale)));
    const int centerX = current.x + current.width / 2;
    const int centerY = current.y + current.height / 2;

    return ApplySizedRect(centerX - width / 2, centerY - height / 2, width, height);
}

LRESULT CALLBACK DesktopOverlayWindow::WndProcThunk(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = reinterpret_cast<DesktopOverlayWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    }

    auto* self = reinterpret_cast<DesktopOverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    return self->WndProc(msg, wParam, lParam);
}

LRESULT DesktopOverlayWindow::WndProc(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_DWMCOMPOSITIONCHANGED:
        ApplyTransparentFrame(m_hwnd);
        return 0;

    case WM_SIZE:
        ResizeWebView();
        return 0;

    case WM_EXITSIZEMOVE:
        NotifyMovedOrSized();
        return 0;

    case WM_CLOSE:
        return 0;

    case WM_DESTROY:
        m_controller.Reset();
        m_webview.Reset();
        m_hwnd = nullptr;
        m_isClosing = false;
        m_isInteractive = true;
        return 0;

    default:
        break;
    }

    return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}

void DesktopOverlayWindow::InitializeWebView() {
    // 用户数据目录不可用时不要抛异常：交给后续 WebView2 环境创建失败路径处理，
    // 避免在窗口创建流程中直接把进程终止。
    DWORD directoryError = ERROR_SUCCESS;
    EnsureDirectoryExists(m_webViewUserDataDir, directoryError);

    auto options = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
    options->put_AdditionalBrowserArguments(
        L"--enable-features=msWebView2EnableDraggableRegions,edge-webview-interactive-dragging");

    CreateCoreWebView2EnvironmentWithOptions(
        nullptr,
        m_webViewUserDataDir.c_str(),
        options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(result) || !env || !m_hwnd) {
                    return result;
                }

                return env->CreateCoreWebView2Controller(
                    m_hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [this](HRESULT controllerResult, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(controllerResult) || !controller || !m_hwnd) {
                                return controllerResult;
                            }

                            m_controller = controller;
                            m_controller->get_CoreWebView2(&m_webview);
                            ResizeWebView();
                            ApplyContentScale(ResolveCurrentScale());

                            ComPtr<ICoreWebView2Controller2> controller2;
                            if (SUCCEEDED(m_controller.As(&controller2))) {
                                controller2->put_DefaultBackgroundColor(COREWEBVIEW2_COLOR{ 0, 0, 0, 0 });
                            }

                            if (m_webview) {
                                ComPtr<ICoreWebView2Settings> settings;
                                if (SUCCEEDED(m_webview->get_Settings(&settings)) && settings) {
                                    settings->put_AreDefaultContextMenusEnabled(FALSE);
                                    settings->put_IsZoomControlEnabled(FALSE);
                                    settings->put_AreHostObjectsAllowed(FALSE);
#ifdef NDEBUG
                                    settings->put_AreDevToolsEnabled(FALSE);
#endif

                                    ComPtr<ICoreWebView2Settings9> settings9;
                                    if (SUCCEEDED(settings.As(&settings9)) && settings9) {
                                        settings9->put_IsNonClientRegionSupportEnabled(TRUE);
                                    }
                                }

                                // Overlay 只承载本机 OverlayServer 的只读视图；
                                // 任何离开该 origin 的导航都可能把外部内容带进宿主。
                                m_webview->add_NavigationStarting(
                                    Callback<ICoreWebView2NavigationStartingEventHandler>(
                                        [this](ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                                            LPWSTR uriRaw = nullptr;
                                            if (FAILED(args->get_Uri(&uriRaw)) || !uriRaw) {
                                                return S_OK;
                                            }

                                            const std::wstring uri(uriRaw);
                                            CoTaskMemFree(uriRaw);

                                            if (!IsSameOriginAllowingLoopback(uri, m_currentUrl)) {
                                                args->put_Cancel(TRUE);
                                            }
                                            return S_OK;
                                        }).Get(),
                                    nullptr);

                                m_webview->add_WebMessageReceived(
                                    Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                        [](ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                                            wchar_t* messageRaw = nullptr;
                                            HRESULT hr = args->TryGetWebMessageAsString(&messageRaw);
                                            if (FAILED(hr)) {
                                                hr = args->get_WebMessageAsJson(&messageRaw);
                                            }

                                            if (SUCCEEDED(hr) && messageRaw) {
                                                // 桌面 Overlay 不发送 IPC；显式以只读界面身份路由，
                                                // 由 IpcRouter 拒绝全部原生命令。
                                                IpcRouter::Get().RouteMessage(
                                                    std::wstring(messageRaw),
                                                    IpcRouter::Surface::DesktopOverlay);
                                                CoTaskMemFree(messageRaw);
                                            }
                                            return S_OK;
                                        }).Get(),
                                    nullptr);

                                m_webview->add_NavigationCompleted(
                                    Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                        [this](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                                            SyncEditModeToWebView();
                                            return S_OK;
                                        }).Get(),
                                    nullptr);

                                m_webview->Navigate(m_currentUrl.c_str());
                            }

                            return S_OK;
                        }).Get());
            }).Get());
}

void DesktopOverlayWindow::ResizeWebView() {
    if (!m_controller || !m_hwnd) {
        return;
    }

    RECT bounds{};
    GetClientRect(m_hwnd, &bounds);
    m_controller->put_Bounds(bounds);
    ApplyContentScale(ResolveCurrentScale());
}

void DesktopOverlayWindow::ApplyContentScale(float scale) {
    if (!m_controller) {
        return;
    }

    scale = std::clamp(scale, kMinOverlayScale, kMaxOverlayScale);
    m_controller->put_ZoomFactor(scale);
}

void DesktopOverlayWindow::ApplyWindowBounds() {
    if (!m_hwnd) {
        return;
    }

    SetWindowPos(
        m_hwnd,
        m_settings.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
        m_settings.x,
        m_settings.y,
        m_settings.width,
        m_settings.height,
        SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void DesktopOverlayWindow::NotifyMovedOrSized() {
    if (!m_manager || !m_hwnd) {
        return;
    }

    m_manager->HandleWindowSettingsChanged(Snapshot());
}

void DesktopOverlayWindow::ApplyInteractiveMode(bool interactive) {
    if (!m_hwnd || m_isInteractive == interactive) {
        return;
    }

    LONG_PTR exStyle = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
    if (interactive) {
        exStyle &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
    } else {
        exStyle |= static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
    }

    SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, exStyle);
    SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
    SetWindowPos(
        m_hwnd,
        nullptr,
        0,
        0,
        0,
        0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    m_isInteractive = interactive;
}

void DesktopOverlayWindow::SyncEditModeToWebView() {
    if (!m_webview) {
        return;
    }

    m_webview->PostWebMessageAsJson(
        m_editMode
            ? L"{\"type\":\"desktop_overlay_edit_mode\",\"editing\":true}"
            : L"{\"type\":\"desktop_overlay_edit_mode\",\"editing\":false}");
}

SIZE DesktopOverlayWindow::ResolveDefaultSize() const {
    int width = 0;
    int height = 0;
    if (ResolveOverlayDefaultDimensions(m_settings.templateId, m_settings.route, width, height)) {
        return SIZE{ width, height };
    }

    return SIZE{ m_settings.width, m_settings.height };
}

float DesktopOverlayWindow::ResolveCurrentScale() const {
    const SIZE defaultSize = ResolveDefaultSize();
    if (defaultSize.cx <= 0 || defaultSize.cy <= 0) {
        return 1.0f;
    }

    const DesktopOverlaySettings current = Snapshot();
    if (current.width <= 0 || current.height <= 0) {
        return 1.0f;
    }

    const float scaleX = static_cast<float>(current.width) / static_cast<float>(defaultSize.cx);
    const float scaleY = static_cast<float>(current.height) / static_cast<float>(defaultSize.cy);
    return std::clamp(std::min(scaleX, scaleY), kMinOverlayScale, kMaxOverlayScale);
}

bool DesktopOverlayWindow::ApplySizedRect(int x, int y, int width, int height) {
    if (!m_hwnd || width <= 0 || height <= 0) {
        return false;
    }

    SetWindowPos(
        m_hwnd,
        m_settings.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
        x,
        y,
        width,
        height,
        SWP_NOACTIVATE | SWP_SHOWWINDOW);
    NotifyMovedOrSized();
    return true;
}
