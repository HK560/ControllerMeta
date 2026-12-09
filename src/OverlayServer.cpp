// OverlayServer.cpp - 极简 HTTP/SSE 服务器，用于 OBS Browser Source 集成
// OverlayServer.cpp - 极简 HTTP/SSE 服务器，用于 OBS Browser Source 集成
//
// 安全边界：
//   - 仅监听回环地址，避免把手柄实时状态暴露到局域网。
//   - SSE 广播只做入队；网络发送由独立 sender 线程串行执行，慢速客户端
//     不会阻塞 WM_INPUT 采集链或 UI 线程，积压超过上限时丢弃最旧帧。
//   - 请求头阶段有接收超时与大小上限，并发连接数有硬上限。
//   - CORS 仅回显本机来源，其他网页无法直接读取 SSE / theme 数据。

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#pragma comment(lib, "ws2_32.lib")

#include "OverlayServer.h"
#include "Utils.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

constexpr size_t kMaxRequestBytes = 16 * 1024;
constexpr size_t kMaxConnections = 24;
constexpr DWORD kClientRecvTimeoutMs = 250;
constexpr DWORD kClientSendTimeoutMs = 100;
constexpr size_t kStaticFileChunkBytes = 64 * 1024;

constexpr uintptr_t kInvalidSocketValue = static_cast<uintptr_t>(~static_cast<uintptr_t>(0));

std::string GetMimeType(const std::filesystem::path& path) {
    std::wstring ext = path.extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), towlower);

    if (ext == L".html") return "text/html; charset=utf-8";
    if (ext == L".js" || ext == L".mjs") return "text/javascript; charset=utf-8";
    if (ext == L".css") return "text/css; charset=utf-8";
    if (ext == L".json") return "application/json; charset=utf-8";
    if (ext == L".svg") return "image/svg+xml";
    if (ext == L".png") return "image/png";
    if (ext == L".jpg" || ext == L".jpeg") return "image/jpeg";
    if (ext == L".webp") return "image/webp";
    if (ext == L".ico") return "image/x-icon";
    if (ext == L".glb") return "model/gltf-binary";
    if (ext == L".gltf") return "model/gltf+json";
    if (ext == L".woff") return "font/woff";
    if (ext == L".woff2") return "font/woff2";
    if (ext == L".txt") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

std::string UrlDecode(const std::string& value) {
    std::string decoded;
    decoded.reserve(value.size());

    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size()) {
            const char hi = value[i + 1];
            const char lo = value[i + 2];
            if (isxdigit(static_cast<unsigned char>(hi)) && isxdigit(static_cast<unsigned char>(lo))) {
                const std::string hex = value.substr(i + 1, 2);
                decoded.push_back(static_cast<char>(strtoul(hex.c_str(), nullptr, 16)));
                i += 2;
                continue;
            }
        }

        decoded.push_back(value[i] == '+' ? ' ' : value[i]);
    }

    return decoded;
}

// 只允许本机来源跨域读取。OBS Browser Source 一般同源访问，
// Vite 调试页位于 http://localhost:5173，也需要放行。
bool IsLoopbackOrigin(const std::string& origin) {
    if (origin.empty()) {
        return false;
    }
    if (origin == "null" || origin == "file://") {
        return true;
    }

    static const char* kAllowedPrefixes[] = {
        "http://localhost:",
        "https://localhost:",
        "http://127.0.0.1:",
        "https://127.0.0.1:",
        "http://[::1]:",
        "https://[::1]:",
    };
    for (const char* prefix : kAllowedPrefixes) {
        const size_t prefixLength = std::strlen(prefix);
        if (origin.size() > prefixLength && origin.compare(0, prefixLength, prefix) == 0) {
            return true;
        }
    }
    return false;
}

std::string ExtractHeaderValue(const std::string& request, const char* headerName) {
    const std::string needle = std::string("\r\n") + headerName + ":";
    const size_t found = request.find(needle);
    if (found == std::string::npos) {
        return {};
    }

    size_t position = found + needle.size();
    const size_t lineEnd = request.find("\r\n", position);
    if (lineEnd == std::string::npos) {
        return {};
    }

    std::string value = request.substr(position, lineEnd - position);
    const size_t first = value.find_first_not_of(" \t");
    if (first == std::string::npos) {
        return {};
    }
    const size_t last = value.find_last_not_of(" \t\r");
    return value.substr(first, last - first + 1);
}

std::string BuildCorsHeaders(const std::string& request) {
    const std::string origin = ExtractHeaderValue(request, "Origin");
    if (!IsLoopbackOrigin(origin)) {
        return {};
    }
    return "Access-Control-Allow-Origin: " + origin + "\r\n" +
           "Vary: Origin\r\n";
}

bool HasPathPrefix(const std::filesystem::path& root, const std::filesystem::path& candidate) {
    const std::wstring rootValue = root.native();
    const std::wstring candidateValue = candidate.native();

    if (candidateValue.size() < rootValue.size()) return false;
    if (_wcsnicmp(candidateValue.c_str(), rootValue.c_str(), rootValue.size()) != 0) return false;
    if (candidateValue.size() == rootValue.size()) return true;

    const wchar_t next = candidateValue[rootValue.size()];
    return next == L'\\' || next == L'/';
}

bool ResolveStaticFilePath(const std::wstring& rootPath,
                           const std::string& requestPath,
                           std::filesystem::path& resolvedPath) {
    if (rootPath.empty()) return false;

    std::string decoded = UrlDecode(requestPath);
    if (decoded.empty() || decoded == "/") {
        decoded = "/index.html";
    }

    std::replace(decoded.begin(), decoded.end(), '\\', '/');
    while (!decoded.empty() && decoded.front() == '/') {
        decoded.erase(decoded.begin());
    }
    if (decoded.empty() || decoded.find("..") != std::string::npos) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path root =
        std::filesystem::weakly_canonical(std::filesystem::path(rootPath), ec);
    if (ec) return false;

    const std::filesystem::path candidate =
        std::filesystem::weakly_canonical(root / Utf8ToWide(decoded), ec);
    if (ec) return false;

    if (!HasPathPrefix(root, candidate)) {
        return false;
    }

    ec.clear();
    if (!std::filesystem::exists(candidate, ec) || std::filesystem::is_directory(candidate, ec)) {
        return false;
    }

    resolvedPath = candidate;
    return true;
}

void ConfigureClientSocket(SOCKET sock) {
    const DWORD recvTimeout = kClientRecvTimeoutMs;
    const DWORD sendTimeout = kClientSendTimeoutMs;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
               reinterpret_cast<const char*>(&recvTimeout), sizeof(recvTimeout));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO,
               reinterpret_cast<const char*>(&sendTimeout), sizeof(sendTimeout));

    const int noDelay = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY,
               reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
}

bool SendAll(SOCKET sock, const char* data, size_t size) {
    size_t sentTotal = 0;
    while (sentTotal < size) {
        const size_t remaining = size - sentTotal;
        const int chunk = static_cast<int>(std::min<size_t>(remaining, 0x7fffffff));
        const int sent = send(sock, data + sentTotal, chunk, 0);
        if (sent == SOCKET_ERROR || sent <= 0) {
            return false;
        }
        sentTotal += static_cast<size_t>(sent);
    }
    return true;
}

bool SendStaticFile(SOCKET sock, const std::filesystem::path& filePath,
                    const std::string& corsHeaders) {
    std::error_code ec;
    const auto fileSize = std::filesystem::file_size(filePath, ec);
    if (ec) return false;

    std::ifstream input(filePath, std::ios::binary);
    if (!input.is_open()) return false;

    const std::string headers =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: " + GetMimeType(filePath) + "\r\n"
        "Content-Length: " + std::to_string(fileSize) + "\r\n" +
        corsHeaders +
        "X-Content-Type-Options: nosniff\r\n"
        "Connection: close\r\n"
        "\r\n";
    if (!SendAll(sock, headers.c_str(), headers.size())) {
        return false;
    }

    char buffer[kStaticFileChunkBytes];
    while (input.good()) {
        input.read(buffer, sizeof(buffer));
        const std::streamsize chunk = input.gcount();
        if (chunk <= 0) break;
        if (!SendAll(sock, buffer, static_cast<size_t>(chunk))) {
            return false;
        }
    }

    return true;
}

SOCKET ToSocket(uintptr_t value) {
    return static_cast<SOCKET>(value);
}

} // namespace

OverlayServer::OverlayServer() = default;

OverlayServer::~OverlayServer() {
    Stop();
}

void OverlayServer::SetStaticRoot(const std::wstring& rootPath) {
    std::lock_guard<std::mutex> lock(m_clientsMutex);
    m_staticRoot = rootPath;
}

int OverlayServer::Start(int preferredPort) {
    if (m_running.load()) return m_port.load();
    if (preferredPort < 0 || preferredPort > 65535) return -1;

#ifndef NDEBUG
    m_htmlContent =
        "<!DOCTYPE html><html><head>"
        "<meta charset='utf-8'>"
        "<title>ControllerMeta Overlay (Debug)</title>"
        "<style>body{background:#0f1117;color:#e4e6ef;font-family:monospace;padding:24px;}"
        "a{color:#4f8cff;}code{background:#1a1d27;padding:2px 6px;border-radius:4px;}</style>"
        "</head><body>"
        "<h2>ControllerMeta Overlay &mdash; Debug Mode</h2>"
        "<p>SSE endpoint: <a href='/events'>/events</a> (loopback origins only)</p>"
        "<p>For OBS Browser Source use: "
        "<a href='http://localhost:5173/#overlay'>http://localhost:5173/#overlay</a></p>"
        "<p>To connect the dev overlay to this SSE server, run in browser console:<br>"
        "<code>localStorage.setItem('cm_sse_url','http://localhost:"
        + std::to_string(preferredPort) + "/events');</code></p>"
        "</body></html>";
#endif

    SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (srv == INVALID_SOCKET) return -1;

    // Windows 上 SO_REUSEADDR 允许后启动进程重复绑定已被占用的端口而不报错，
    // 会绕过下方的随机端口回退逻辑；使用 SO_EXCLUSIVEADDRUSE 防止多开实例端口劫持。
    int exclusive = 1;
    setsockopt(srv, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
               reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    // 仅监听回环地址：手柄实时数据不应默认暴露到局域网。
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(static_cast<u_short>(preferredPort));

    if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        if (preferredPort == 0) {
            closesocket(srv);
            return -1;
        }
        addr.sin_port = 0;
        if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
            closesocket(srv);
            return -1;
        }
    }

    int addrLen = sizeof(addr);
    getsockname(srv, reinterpret_cast<sockaddr*>(&addr), &addrLen);
    const int actualPort = ntohs(addr.sin_port);

    if (listen(srv, SOMAXCONN) == SOCKET_ERROR) {
        closesocket(srv);
        return -1;
    }

    m_serverSocket.store(static_cast<uintptr_t>(srv));
    m_port.store(actualPort);
    m_running.store(true);

    m_acceptThread = std::thread(&OverlayServer::AcceptLoop, this);
    m_senderThread = std::thread(&OverlayServer::SenderLoop, this);
    return actualPort;
}

void OverlayServer::Stop() {
    if (!m_running.exchange(false)) return;

    const uintptr_t serverValue = m_serverSocket.exchange(kInvalidSocketValue);
    if (serverValue != kInvalidSocketValue) {
        closesocket(ToSocket(serverValue));
    }

    ShutdownAllClientSockets();
    m_sendCv.notify_all();

    if (m_acceptThread.joinable()) m_acceptThread.join();
    if (m_senderThread.joinable()) m_senderThread.join();

    ReapClientWorkers(true);

    std::lock_guard<std::mutex> lock(m_clientsMutex);
    m_sseClients.clear();
    m_activeSockets.clear();
    m_sendQueue.clear();
    m_activeConnectionCount = 0;
}

void OverlayServer::ShutdownAllClientSockets() {
    std::vector<uintptr_t> sockets;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        sockets.assign(m_activeSockets.begin(), m_activeSockets.end());
        m_sseClients.clear();
    }

    // 只 shutdown 不 close：套接字由各自的工作线程负责关闭，
    // 避免句柄复用后误关其他连接。
    for (uintptr_t value : sockets) {
        shutdown(ToSocket(value), SD_BOTH);
    }
}

void OverlayServer::ReapClientWorkers(bool joinAll) {
    std::vector<ClientWorker> workersToJoin;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        auto it = m_clientWorkers.begin();
        while (it != m_clientWorkers.end()) {
            if (joinAll || it->finished->load(std::memory_order_acquire)) {
                workersToJoin.push_back(std::move(*it));
                it = m_clientWorkers.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (ClientWorker& worker : workersToJoin) {
        if (worker.thread.joinable()) {
            worker.thread.join();
        }
    }
}

void OverlayServer::EnqueueFrameLocked(const std::string& frame) {
    if (!m_running.load()) return;
    if (m_sendQueue.size() >= kMaxQueuedFrames) {
        // 慢速消费或渲染阻塞时丢弃最旧帧，保证延迟与内存有界。
        m_sendQueue.pop_front();
    }
    m_sendQueue.push_back(frame);
}

void OverlayServer::RemoveSseClientLocked(uintptr_t clientSocket) {
    m_sseClients.erase(
        std::remove(m_sseClients.begin(), m_sseClients.end(), clientSocket),
        m_sseClients.end());
}

void OverlayServer::BroadcastFrame(const std::string& frame) {
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        if (m_sseClients.empty()) return;
        EnqueueFrameLocked(frame);
    }
    m_sendCv.notify_one();
}

void OverlayServer::BroadcastGamepadData(const std::string& json) {
    if (!m_running.load() || json.empty()) return;

    m_lastHeartbeatMs.store(GetTickCount64(), std::memory_order_relaxed);

    std::string frame = "data: ";
    frame += json;
    frame += "\n\n";
    BroadcastFrame(frame);
}

void OverlayServer::SetTheme(const std::string& theme) {
    std::string frame;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        m_currentTheme = theme;
        if (!m_running.load() || m_sseClients.empty()) return;
        frame = "data: {\"type\":\"theme_update\",\"theme\":\"" + theme + "\"}\n\n";
        EnqueueFrameLocked(frame);
    }
    m_sendCv.notify_one();
}

void OverlayServer::SetStyles(const std::string& stylesJson) {
    std::string frame;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        m_currentStyles = stylesJson;
        if (!m_running.load() || m_sseClients.empty()) return;
        frame = "data: {\"type\":\"ui_sync\",\"data\":" + stylesJson + "}\n\n";
        EnqueueFrameLocked(frame);
    }
    m_sendCv.notify_one();
}

void OverlayServer::SetMaxPoints(int maxPoints) {
    std::string frame;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        m_maxPoints = maxPoints;
        if (!m_running.load() || m_sseClients.empty()) return;
        frame = "data: {\"type\":\"settings_update\",\"maxPoints\":" +
                std::to_string(maxPoints) + "}\n\n";
        EnqueueFrameLocked(frame);
    }
    m_sendCv.notify_one();
}

void OverlayServer::SetMotionSettings(const std::string& settingsJson) {
    if (settingsJson.empty()) return;

    std::string frame;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        m_currentMotionSettings = settingsJson;
        if (!m_running.load() || m_sseClients.empty()) return;
        frame = "data: {\"type\": \"motion_settings\", \"settings\": " + settingsJson + "}\n\n";
        EnqueueFrameLocked(frame);
    }
    m_sendCv.notify_one();
}

void OverlayServer::TriggerMotionReset() {
    if (!m_running.load()) return;

    BroadcastFrame("data: {\"type\": \"motion_reset\"}\n\n");
}

void OverlayServer::SetVisualizerLayout(const std::string& layout) {
    // 仅允许白名单内的布局标识，防止非法字符破坏 SSE JSON 帧
    std::string safeLayout = "auto";
    if (layout == "auto" || layout == "xbox" || layout == "xbox-sym" ||
        layout == "switch" || layout == "ds4" || layout == "ds5" || layout == "dse") {
        safeLayout = layout;
    }

    std::string frame;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        m_currentVisualizerLayout = safeLayout;
        if (!m_running.load() || m_sseClients.empty()) return;
        frame = "data: {\"type\":\"visualizer_layout\",\"layout\":\"" + safeLayout + "\"}\n\n";
        EnqueueFrameLocked(frame);
    }
    m_sendCv.notify_one();
}

void OverlayServer::SendHeartbeatIfNeeded(uint64_t nowMs) {
    if (!m_running.load()) return;

    const uint64_t last = m_lastHeartbeatMs.load(std::memory_order_relaxed);
    if (nowMs < last || nowMs - last < 15000) return;
    m_lastHeartbeatMs.store(nowMs, std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        if (m_sseClients.empty()) return;
        // SSE 协议标准注释保活帧（客户端解析器静默忽略）；
        // 发送失败由 sender 线程回收对应半开连接。
        EnqueueFrameLocked(": keep-alive\n\n");
    }
    m_sendCv.notify_one();
}

bool OverlayServer::HasClients() const {
    if (!m_running.load()) return false;
    std::lock_guard<std::mutex> lock(m_clientsMutex);
    return !m_sseClients.empty();
}

void OverlayServer::AcceptLoop() {
    while (m_running.load()) {
        SOCKET client = accept(ToSocket(m_serverSocket.load()), nullptr, nullptr);
        if (client == INVALID_SOCKET) {
            if (!m_running.load()) break;
            // 监听套接字已关闭或出现瞬时错误；短暂退避后继续，避免忙等。
            Sleep(10);
            continue;
        }

        ConfigureClientSocket(client);

        bool accepted = false;
        {
            std::lock_guard<std::mutex> lock(m_clientsMutex);
            if (m_running.load() && m_activeConnectionCount < kMaxConnections) {
                ++m_activeConnectionCount;
                m_activeSockets.insert(static_cast<uintptr_t>(client));
                accepted = true;
            }
        }

        if (!accepted) {
            static const char kBusyResponse[] =
                "HTTP/1.1 503 Service Unavailable\r\n"
                "Content-Length: 0\r\n"
                "Connection: close\r\n"
                "\r\n";
            send(client, kBusyResponse, static_cast<int>(sizeof(kBusyResponse) - 1), 0);
            closesocket(client);
            continue;
        }

        ReapClientWorkers(false);

        auto finished = std::make_shared<std::atomic_bool>(false);
        const uintptr_t clientValue = static_cast<uintptr_t>(client);
        std::thread worker([this, clientValue, finished]() {
            HandleClient(clientValue);

            {
                std::lock_guard<std::mutex> lock(m_clientsMutex);
                RemoveSseClientLocked(clientValue);
                m_activeSockets.erase(clientValue);
                if (m_activeConnectionCount > 0) {
                    --m_activeConnectionCount;
                }
            }

            closesocket(ToSocket(clientValue));
            finished->store(true, std::memory_order_release);
            // 唤醒 accept 线程回收已完成的工作线程。
            m_sendCv.notify_all();
        });

        {
            std::lock_guard<std::mutex> lock(m_clientsMutex);
            m_clientWorkers.push_back(ClientWorker{ std::move(worker), std::move(finished) });
        }
    }
}

void OverlayServer::SenderLoop() {
    std::deque<std::string> batch;

    while (true) {
        {
            std::unique_lock<std::mutex> lock(m_clientsMutex);
            m_sendCv.wait_for(lock, std::chrono::milliseconds(250), [this]() {
                return !m_running.load() || !m_sendQueue.empty();
            });
            if (!m_running.load() && m_sendQueue.empty()) {
                break;
            }
            if (!m_sendQueue.empty()) {
                batch.swap(m_sendQueue);
            }
        }

        // 空闲时顺带回收已结束的工作线程，避免长期运行时线程对象无限累积。
        ReapClientWorkers(false);

        if (batch.empty()) {
            continue;
        }

        for (const std::string& frame : batch) {
            std::lock_guard<std::mutex> lock(m_clientsMutex);
            if (m_sseClients.empty()) {
                break;
            }

            auto it = m_sseClients.begin();
            while (it != m_sseClients.end()) {
                const SOCKET sock = ToSocket(*it);
                const int sent = send(sock, frame.data(), static_cast<int>(frame.size()), 0);
                if (sent == SOCKET_ERROR || sent != static_cast<int>(frame.size())) {
                    // 慢速或已断开的客户端：立即断开，由工作线程回收套接字。
                    shutdown(sock, SD_BOTH);
                    it = m_sseClients.erase(it);
                } else {
                    ++it;
                }
            }
        }

        batch.clear();
    }
}

void OverlayServer::HandleClient(uintptr_t clientSocket) {
    SOCKET sock = ToSocket(clientSocket);

    std::string request;
    request.reserve(512);
    char buf[2048];
    while (true) {
        const int n = recv(sock, buf, static_cast<int>(sizeof(buf) - 1), 0);
        if (n <= 0) {
            return;
        }
        buf[n] = '\0';
        request.append(buf, static_cast<size_t>(n));
        if (request.find("\r\n\r\n") != std::string::npos) break;
        if (request.size() > kMaxRequestBytes) {
            return;
        }
    }

    std::string path;
    {
        size_t methodEnd = request.find(' ');
        if (methodEnd == std::string::npos) { return; }
        size_t pathStart = methodEnd + 1;
        size_t pathEnd = request.find(' ', pathStart);
        if (pathEnd == std::string::npos) { return; }
        path = request.substr(pathStart, pathEnd - pathStart);
        size_t q = path.find('?');
        if (q != std::string::npos) path = path.substr(0, q);
    }

    const std::string corsHeaders = BuildCorsHeaders(request);

    if (path == "/events") {
        const std::string headers =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/event-stream\r\n"
            "Cache-Control: no-cache\r\n"
            "Connection: keep-alive\r\n" +
            corsHeaders +
            "X-Content-Type-Options: nosniff\r\n"
            "X-Accel-Buffering: no\r\n"
            "\r\n";

        if (!SendAll(sock, headers.c_str(), headers.size())) {
            return;
        }

        {
            std::lock_guard<std::mutex> lock(m_clientsMutex);
            if (!m_running.load()) {
                return;
            }

            m_sseClients.push_back(clientSocket);

            // 初始状态与注册在同一把锁内完成，保证这些帧先进入队列，
            // 且不会与 sender 线程对同一套接字并发写导致帧被撕裂。
            EnqueueFrameLocked(
                "data: {\"type\":\"theme_update\",\"theme\":\"" + m_currentTheme + "\"}\n\n");
            EnqueueFrameLocked(
                "data: {\"type\":\"settings_update\",\"maxPoints\":" +
                std::to_string(m_maxPoints) + "}\n\n");
            if (!m_currentStyles.empty()) {
                EnqueueFrameLocked("data: {\"type\":\"ui_sync\",\"data\":" + m_currentStyles + "}\n\n");
            }
            if (!m_currentMotionSettings.empty()) {
                EnqueueFrameLocked(
                    "data: {\"type\": \"motion_settings\", \"settings\": " +
                    m_currentMotionSettings + "}\n\n");
            }
            EnqueueFrameLocked(
                "data: {\"type\":\"visualizer_layout\",\"layout\":\"" +
                m_currentVisualizerLayout + "\"}\n\n");
        }
        m_sendCv.notify_all();

        // 保持连接存活：客户端一般不发送数据，recv 只用于探测断开。
        // 停止服务时 Stop() 会 shutdown 该套接字，使 recv 立即返回。
        char drain[256];
        while (m_running.load()) {
            const int n = recv(sock, drain, static_cast<int>(sizeof(drain)), 0);
            if (n == 0) break;
            if (n == SOCKET_ERROR) {
                const int error = WSAGetLastError();
                if (error == WSAETIMEDOUT || error == WSAEWOULDBLOCK) {
                    continue;
                }
                break;
            }
        }
        return;
    }

    if (path == "/theme") {
        std::string themeJson;
        {
            std::lock_guard<std::mutex> lock(m_clientsMutex);
            themeJson = "{\"type\":\"theme_update\",\"theme\":\"" + m_currentTheme + "\"";
            if (!m_currentStyles.empty()) {
                themeJson += ",\"ui_sync\":" + m_currentStyles;
            }
            themeJson += "}";
        }
        const std::string response =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: application/json\r\n" +
            corsHeaders +
            "Cache-Control: no-cache\r\n"
            "X-Content-Type-Options: nosniff\r\n"
            "Content-Length: " + std::to_string(themeJson.size()) + "\r\n"
            "Connection: close\r\n"
            "\r\n" + themeJson;
        SendAll(sock, response.c_str(), response.size());
        return;
    }

#ifdef NDEBUG
    std::filesystem::path filePath;
    std::wstring staticRoot;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        staticRoot = m_staticRoot;
    }
    if (ResolveStaticFilePath(staticRoot, path, filePath)) {
        SendStaticFile(sock, filePath, corsHeaders);
        return;
    }
#else
    if (path == "/" || path == "/index.html") {
        if (m_htmlContent.empty()) {
            static const char kUnavailable[] =
                "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            SendAll(sock, kUnavailable, sizeof(kUnavailable) - 1);
            return;
        }

        const std::string headers =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/html; charset=utf-8\r\n"
            "Content-Length: " + std::to_string(m_htmlContent.size()) + "\r\n"
            "X-Content-Type-Options: nosniff\r\n"
            "Connection: close\r\n"
            "\r\n";
        if (SendAll(sock, headers.c_str(), headers.size())) {
            SendAll(sock, m_htmlContent.data(), m_htmlContent.size());
        }
        return;
    }
#endif

    static const char kNotFound[] =
        "HTTP/1.1 404 Not Found\r\n"
        "Content-Length: 0\r\n"
        "Connection: close\r\n"
        "\r\n";
    SendAll(sock, kNotFound, sizeof(kNotFound) - 1);
}
