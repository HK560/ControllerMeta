#pragma once
#define NOMINMAX
#include <Windows.h>
#include <wrl.h>
#include <WebView2.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "tools/ToolDescriptor.h"

class ToolWindow;

// 独立工具窗口统一管理器（单例）：负责生命周期、共享 WebView2 环境、
// 安全隔离的 IPC 路由、按需数据流分发及跨线程 UI 回调投递。
class ToolWindowManager {
public:
    static constexpr UINT kUiCallbackMessage = WM_APP + 51;

    static ToolWindowManager& Get();

    void Initialize(HINSTANCE instance,
                    HWND mainHwnd,
                    DWORD uiThreadId,
                    Microsoft::WRL::ComPtr<ICoreWebView2Environment> sharedEnv,
                    const std::wstring& frontendAssetsDir,
                    const std::wstring& baseUrl);

    // 打开或激活指定 toolId 的独立窗口
    bool OpenTool(const std::string& toolId);
    // 关闭指定 toolId 的全部活动窗口
    bool CloseTool(const std::string& toolId);
    // 向主窗口推送当前运行中的工具 ID 列表
    void NotifyMainWindowOpenTools() const;

    // 处理来自 ToolWindow WebView2 的隔离 IPC 消息
    void HandleToolMessage(const std::string& windowId,
                           const std::string& toolId,
                           const std::wstring& message);

    // 广播主题切换（同步 DWM 标题栏 + 前端 theme_update）
    void BroadcastTheme(bool isDark);
    // 广播设备列表变更给订阅了 kToolSubDeviceList 的工具窗口
    void BroadcastDeviceList(const std::string& deviceListJson);
    // 按需转发已序列化的 gamepad_data JSON（无订阅者时单次原子判断即跳过）
    void BroadcastGamepadData(const std::string& gamepadDataJson);
    bool HasGamepadStreamSubscribers() const {
        return (m_activeSubscriptionMask.load(std::memory_order_acquire) & kToolSubGamepadStream) != 0;
    }

    // 供后台工作线程把回包/事件安全切回 UI 线程执行
    void PostToUiThread(std::function<void()> fn);
    void DrainUiCallbacks();

    // 主程序退出时关闭全部独立工具窗口
    void Shutdown();

private:
    ToolWindowManager() = default;

    ToolWindow* FindWindowById(const std::string& windowId);
    ToolWindow* FindFirstWindowByToolId(const std::string& toolId);
    void HandleWindowDestroyed(const std::string& windowId);
    void RecomputeSubscriptionMask();
    void SendToolResponse(const std::string& windowId,
                          const std::string& toolId,
                          const std::string& requestId,
                          bool ok,
                          const std::string& dataJson,
                          const std::string& error);
    void SendInitialSyncToWindow(ToolWindow& window);
    std::wstring BuildToolUrl(const std::string& toolId, const std::string& windowId) const;
    std::string NextWindowId();

    HINSTANCE m_instance = nullptr;
    HWND m_mainHwnd = nullptr;
    DWORD m_uiThreadId = 0;
    Microsoft::WRL::ComPtr<ICoreWebView2Environment> m_sharedEnv;
    std::wstring m_frontendAssetsDir;
    std::wstring m_baseUrl;
    uint64_t m_windowSeq = 0;

    std::vector<std::unique_ptr<ToolWindow>> m_windows;
    std::atomic<uint32_t> m_activeSubscriptionMask{ kToolSubNone };

    std::string m_lastDeviceListJson;

    std::mutex m_uiQueueMutex;
    std::deque<std::function<void()>> m_uiQueue;
};
