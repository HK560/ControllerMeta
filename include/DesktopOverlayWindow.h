#pragma once

#define NOMINMAX
#include <Windows.h>
#include <wrl.h>
#include <WebView2.h>

#include <string>

#include "SettingsManager.h"

class DesktopOverlayWindowManager;

class DesktopOverlayWindow {
public:
    DesktopOverlayWindow();
    ~DesktopOverlayWindow();

    bool Create(HINSTANCE instance,
                const std::wstring& webViewUserDataDir,
                const DesktopOverlaySettings& initialSettings,
                const std::wstring& initialUrl,
                DesktopOverlayWindowManager* manager,
                bool initialEditMode = false);

    void Close();
    void UpdateSettings(const DesktopOverlaySettings& settings, const std::wstring* newUrl = nullptr);
    void SetEditMode(bool editMode);
    DesktopOverlaySettings Snapshot() const;
    bool ScaleByStep(int direction);
    bool ApplyScale(float scale);

    HWND GetHwnd() const { return m_hwnd; }
    const std::string& GetId() const { return m_settings.id; }
    static LRESULT CALLBACK WndProcThunk(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    LRESULT WndProc(UINT msg, WPARAM wParam, LPARAM lParam);

    void InitializeWebView();
    void ResizeWebView();
    void ApplyContentScale(float scale);
    void ApplyWindowBounds();
    void NotifyMovedOrSized();
    void ApplyInteractiveMode(bool interactive);
    void SyncEditModeToWebView();
    SIZE ResolveDefaultSize() const;
    float ResolveCurrentScale() const;
    bool ApplySizedRect(int x, int y, int width, int height);

    HINSTANCE m_instance = nullptr;
    HWND m_hwnd = nullptr;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> m_controller;
    Microsoft::WRL::ComPtr<ICoreWebView2> m_webview;
    std::wstring m_webViewUserDataDir;
    std::wstring m_currentUrl;
    DesktopOverlaySettings m_settings;
    DesktopOverlayWindowManager* m_manager = nullptr;
    bool m_isClosing = false;
    bool m_isInteractive = true;
    bool m_editMode = false;
};
