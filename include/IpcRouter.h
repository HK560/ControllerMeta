#pragma once
#include <string>
#include <memory>
#include "rapidjson/document.h"

class GamepadManager;
class OverlayServer;

// IpcRouter：负责分发与处理来自 WebView2 前端的 IPC 消息
class IpcRouter {
public:
    // 消息来源界面。桌面 Overlay 只承载只读预览；ToolWindow 由 ToolWindowManager 独立隔离路由。
    enum class Surface {
        MainWindow,
        DesktopOverlay,
        ToolWindow,
    };

    static IpcRouter& Get();

    void RouteMessage(const std::wstring& message, Surface surface = Surface::MainWindow);

private:
    IpcRouter() = default;

    void HandleAppMessage(const std::string& type, const rapidjson::Document& doc, const std::wstring& message);
    void HandleGamepadMessage(const std::string& type, const rapidjson::Document& doc, const std::wstring& message);
    void HandleSettingsMessage(const std::string& type, const rapidjson::Document& doc, const std::wstring& message);
    void HandleDatabaseMessage(const std::string& type, const rapidjson::Document& doc, const std::wstring& message);

    std::string WideToUtf8(const std::wstring& s);
};
