#pragma once
#define NOMINMAX
#include <Windows.h>
#include <dwmapi.h>
#include <wrl.h>
#include <WebView2.h>
#include <string>
#include <deque>
#include <mutex>
#include <atomic>
#include <fstream>

// 应用宿主层单例：管理 Win32 窗口主题、文件日志和 WebView2 IPC 桥。
// 自由函数 PostJson() 与 LogToFrontend() 均委托给此类处理。
class AppHost {
public:
    static AppHost& Get();

    void InitFileLogger(const std::wstring& appDataDir);
    void ShutdownFileLogger();
    void SetUiDispatcher(HWND hwnd, DWORD threadId);

    // 绑定 WebView2 实例以启用 IPC 推送，在 OnWebViewReady() 中调用一次
    void SetWebView(Microsoft::WRL::ComPtr<ICoreWebView2> webview);
    void SetFrontendReady(bool ready);
    void SetWindowActive(bool active) { m_windowActive = active; }
    bool IsWindowActive() const { return m_windowActive; }

    void PostJson(const std::string& json);

    // 向前端与本地日志文件输出结构化日志（level: "info" | "warn" | "error" | "debug"）
    void LogToFrontend(const std::string& msg, const std::string& level = "info");

    // 在前端展示 Toast 提示（message 可为文本或 i18n key）
    void ShowToast(const std::string& message,
                   const std::string& level = "info",
                   int durationMs = 2500);

    // 刷新前端就绪前积压的日志队列
    void FlushLogQueue();

    void SetAppTheme(HWND hwnd,
                     Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller,
                     bool isDark);

    bool IsFrontendReady() const { return m_frontendReady.load(std::memory_order_acquire); }
    Microsoft::WRL::ComPtr<ICoreWebView2> GetWebView() const { return m_webview; }
    std::wstring GetLogsDir() const;

private:
    AppHost() = default;

    // 日志文件轮转，仅保留最新的 maxKeep-1 份
    void RotateLogFiles(const std::wstring& logsDir, int maxKeep);

    Microsoft::WRL::ComPtr<ICoreWebView2> m_webview;
    std::atomic<bool> m_frontendReady { false };
    bool m_windowActive = true;
    std::atomic<HWND> m_uiHwnd { nullptr };
    std::atomic<DWORD> m_uiThreadId { 0 };

    std::deque<std::pair<std::string, std::string>> m_logQueue;
    std::mutex m_logQueueMutex;

    std::wstring  m_logsDir;
    std::ofstream m_logFile;
    mutable std::mutex m_logFileMutex;
};

// PostJson 的自由函数桥接，供现有调用方直接使用
void PostJson(const std::string& json);
