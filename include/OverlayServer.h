#pragma once

// OverlayServer：极简 HTTP/SSE 服务器，供 OBS Browser Source 采集透明浮窗
//
// 线程模型：
//   - accept 线程：接收连接、限制并发数、管理客户端工作线程生命周期
//   - 客户端工作线程：解析请求、发送响应与服务 SSE 连接
//   - sender 线程：串行消费发送队列，网络 I/O 永不进入采集热路径
// 采集热路径（WM_INPUT）只做一次入队，不会阻塞在慢速客户端上。

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

// Windows 上 SOCKET 本质是 uintptr_t typedef，用 uintptr_t 存储以避免 <winsock2.h> 头文件顺序冲突

class OverlayServer {
public:
    OverlayServer();
    ~OverlayServer();

    OverlayServer(const OverlayServer&) = delete;
    OverlayServer& operator=(const OverlayServer&) = delete;

    // 启动 HTTP 服务器。返回实际绑定的端口，失败返回 -1。
    // 默认仅监听 127.0.0.1，避免把手柄实时状态暴露到局域网。
    int Start(int preferredPort = 24560);

    // 停止服务器，并回收全部工作线程与连接。
    void Stop();

    // 设置 Release 静态前端根目录（主界面与 Overlay 共用）。
    void SetStaticRoot(const std::wstring& rootPath);

    // 向所有活跃的 SSE (Server-Sent Events) 客户端广播手柄状态 JSON（线程安全）。
    // OBS 中的浏览器源通过此通道获取跨进程的实时数据。
    void BroadcastGamepadData(const std::string& json);

    // 更新当前主题 ("dark" 或 "light") 并广播给所有 overlay 客户端进行 UI 切换。
    void SetTheme(const std::string& theme);

    // 更新覆盖层 UI 样式和语言包，并广播给所有 overlay 客户端。
    void SetStyles(const std::string& stylesJson);

    // 更新覆盖层设置（如圆形轨迹最大采样点数）并同步至前端。
    void SetMaxPoints(int maxPoints);

    // 广播运动姿态的初始角度和自动重置参数到所有的外部覆盖层。
    void SetMotionSettings(const std::string& settingsJson);

    // 广播重置四元数姿态角度信标。
    void TriggerMotionReset();

    // 更新并广播可视化手柄布局（如 "auto"、"xbox"、"xbox-sym" 等）到所有覆盖层客户端。
    void SetVisualizerLayout(const std::string& layout);

    // 发送 SSE 保活心跳帧并清理半开失效套接字（默认 15 秒间隔）
    void SendHeartbeatIfNeeded(uint64_t nowMs);

    int GetPort() const { return m_port.load(); }
    bool IsRunning() const { return m_running.load(); }
    bool HasClients() const;

    // 单帧最大排队数量：超过后丢弃最旧的帧，保持内存和延迟有界。
    static constexpr size_t kMaxQueuedFrames = 240;

private:
    struct ClientWorker {
        std::thread thread;
        std::shared_ptr<std::atomic_bool> finished;
    };

    void AcceptLoop();
    void HandleClient(uintptr_t clientSocket);
    void SenderLoop();
    void BroadcastFrame(const std::string& frame);

    // 以下 helper 要求调用方已持有 m_clientsMutex。
    void EnqueueFrameLocked(const std::string& frame);
    void RemoveSseClientLocked(uintptr_t clientSocket);

    void ReapClientWorkers(bool joinAll);
    void ShutdownAllClientSockets();

    std::atomic<bool>     m_running{false};
    std::atomic<int>      m_port{0};
    std::atomic<uint64_t> m_lastHeartbeatMs{0};
    std::atomic<uintptr_t> m_serverSocket{
        static_cast<uintptr_t>(~static_cast<uintptr_t>(0))};

    std::thread m_acceptThread;
    std::thread m_senderThread;

    mutable std::mutex      m_clientsMutex;
    std::vector<uintptr_t>  m_sseClients;       // 需要接收广播的 SSE 套接字
    std::unordered_set<uintptr_t> m_activeSockets; // 所有仍存活的连接
    std::deque<std::string> m_sendQueue;        // sender 线程的待发帧
    std::condition_variable m_sendCv;
    std::vector<ClientWorker> m_clientWorkers;
    size_t                  m_activeConnectionCount = 0;

    std::wstring m_staticRoot;              // Release 静态前端根目录
    std::string m_htmlContent;              // Debug 模式 GET / 占位 HTML
    std::string m_currentTheme{ "dark" };   // 当前主题（"dark" | "light"），同步给覆盖层客户端
    std::string m_currentStyles;            // 覆盖层 UI 样式与语言包 JSON 数据
    std::string m_currentMotionSettings{};  // 缓存的运动姿态设置负载，供新接入客户端立即同步
    std::string m_currentVisualizerLayout{ "auto" }; // 缓存的可视化布局覆盖参数
    int         m_maxPoints{ 2500 };        // 环形采样缓冲区大小，同步给覆盖层客户端
};
