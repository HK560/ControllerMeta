#pragma once
#define NOMINMAX
#include <Windows.h>
#include <wrl.h>
#include <WebView2.h>
#include <cstdint>
#include <functional>
#include <string>
#include "tools/ToolDescriptor.h"

// 单个独立工具窗口：标准 Win32 顶层窗口 + 共享 WebView2 Environment 创建的 WebView2 控制器
class ToolWindow {
public:
    using MessageCallback = std::function<void(const std::string& windowId,
                                               const std::string& toolId,
                                               const std::wstring& message)>;
    using DestroyCallback = std::function<void(const std::string& windowId)>;

    ToolWindow() = default;
    ~ToolWindow();

    ToolWindow(const ToolWindow&) = delete;
    ToolWindow& operator=(const ToolWindow&) = delete;

    bool Create(HINSTANCE instance,
                Microsoft::WRL::ComPtr<ICoreWebView2Environment> sharedEnv,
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
                DestroyCallback onDestroy);

    void Close();
    void Activate();
    void ApplyDarkTheme(bool isDark);
    void PostJson(const std::string& json);

    const std::string& GetWindowId() const { return m_windowId; }
    const std::string& GetToolId() const { return m_descriptor.id; }
    HWND GetHwnd() const { return m_hwnd; }

    void SetSubscriptions(uint32_t mask) { m_subscriptions = mask & m_descriptor.allowedSubscriptions; }
    uint32_t GetSubscriptions() const { return m_subscriptions; }

    static LRESULT CALLBACK WndProcThunk(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);
    void InitializeWebView();
    void ResizeWebView();

    HINSTANCE m_instance = nullptr;
    HWND m_hwnd = nullptr;
    Microsoft::WRL::ComPtr<ICoreWebView2Environment> m_sharedEnv;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> m_controller;
    Microsoft::WRL::ComPtr<ICoreWebView2> m_webview;

    ToolDescriptor m_descriptor;
    std::string m_windowId;
    std::wstring m_initialUrl;
    std::wstring m_frontendAssetsDir;
    bool m_isDarkTheme = true;
    bool m_isClosing = false;
    uint32_t m_subscriptions = kToolSubNone;

    MessageCallback m_onMessage;
    DestroyCallback m_onDestroy;
};
