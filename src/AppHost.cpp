#include "AppHost.h"
#include "BuildInfo.h"
#include <filesystem>
#include <algorithm>

using namespace Microsoft::WRL;

AppHost& AppHost::Get() {
    static AppHost instance;
    return instance;
}

void AppHost::RotateLogFiles(const std::wstring& logsDir, int maxKeep) {
    namespace fs = std::filesystem;
    std::vector<fs::path> logs;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(logsDir, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == L".log") {
            logs.push_back(entry.path());
        }
    }
    if ((int)logs.size() < maxKeep) return;

    std::sort(logs.begin(), logs.end()); // Filename = timestamp, lexicographic = chronological
    int toDelete = (int)logs.size() - (maxKeep - 1);
    for (int i = 0; i < toDelete; ++i) {
        fs::remove(logs[i], ec);
    }
}

void AppHost::InitFileLogger(const std::wstring& appDataDir) {
    std::wstring logsDir = appDataDir + L"\\logs";
    {
        std::lock_guard<std::mutex> lk(m_logFileMutex);
        m_logsDir = logsDir;
    }
    CreateDirectoryW(logsDir.c_str(), NULL);

    RotateLogFiles(logsDir, 5);

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t filename[64];
    swprintf_s(filename, L"%04d-%02d-%02d_%02d-%02d-%02d.log",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    std::wstring logPath = logsDir + L"\\" + filename;
    m_logFile.open(logPath, std::ios::out | std::ios::trunc);
    if (m_logFile.is_open()) {
        char header[128];
        snprintf(header, sizeof(header),
            "ControllerMeta v" APP_VERSION_STR " - Log started at %04d-%02d-%02d %02d:%02d:%02d\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        m_logFile << header;
        m_logFile.flush();
    }
}

void AppHost::ShutdownFileLogger() {
    std::lock_guard<std::mutex> lk(m_logFileMutex);
    if (m_logFile.is_open()) {
        m_logFile.close();
    }
}

std::wstring AppHost::GetLogsDir() const {
    std::lock_guard<std::mutex> lk(m_logFileMutex);
    return m_logsDir;
}

void AppHost::SetUiDispatcher(HWND hwnd, DWORD threadId) {
    m_uiHwnd.store(hwnd, std::memory_order_release);
    m_uiThreadId.store(threadId, std::memory_order_release);
}

void AppHost::SetWebView(ComPtr<ICoreWebView2> webview) {
    m_webview = webview;
}

void AppHost::SetFrontendReady(bool ready) {
    {
        std::lock_guard<std::mutex> lock(m_logQueueMutex);
        m_frontendReady.store(ready, std::memory_order_release);
    }
    if (ready) {
        FlushLogQueue();
    }
}

static std::wstring Utf8ToWideInternal(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring ws(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), ws.data(), len);
    return ws;
}

void AppHost::PostJson(const std::string& json) {
    if (json.empty()) return;

    const DWORD uiThreadId = m_uiThreadId.load(std::memory_order_acquire);
    if (uiThreadId != 0 && GetCurrentThreadId() != uiThreadId) {
        HWND hwnd = m_uiHwnd.load(std::memory_order_acquire);
        if (!hwnd) return;

        auto* pendingJson = new std::string(json);
        if (!PostMessage(hwnd, WM_APP + 50, 0, reinterpret_cast<LPARAM>(pendingJson))) {
            delete pendingJson;
        }
        return;
    }

    if (m_webview) {
        m_webview->PostWebMessageAsJson(Utf8ToWideInternal(json).c_str());
    }
}

void AppHost::LogToFrontend(const std::string& msg, const std::string& level) {
    // 先写入磁盘日志文件（线程安全），再推送到前端或暂存队列
    {
        std::lock_guard<std::mutex> lk(m_logFileMutex);
        if (m_logFile.is_open()) {
            SYSTEMTIME st;
            GetLocalTime(&st);
            char timeBuf[32];
            snprintf(timeBuf, sizeof(timeBuf), "[%02d:%02d:%02d.%03d]",
                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
            m_logFile << timeBuf << " [" << level << "] " << msg << "\n";
            m_logFile.flush();
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_logQueueMutex);
        if (!m_frontendReady.load(std::memory_order_acquire)) {
            m_logQueue.push_back({msg, level});
            if (m_logQueue.size() > 2000) m_logQueue.pop_front();
            return;
        }
    }

    // 热路径：直接字符串拼接构造 JSON 避免频繁分配文档对象
    std::string json = "{\"type\":\"log\",\"level\":\"" + level + "\",\"message\":\"";
    for (char c : msg) {
        switch (c) {
            case '"':  json += "\\\""; break;
            case '\\': json += "\\\\"; break;
            case '\n': json += "\\n";  break;
            case '\r': json += "\\r";  break;
            case '\t': json += "\\t";  break;
            default:   json += c;      break;
        }
    }
    json += "\"}";
    PostJson(json);
}

void AppHost::FlushLogQueue() {
    std::deque<std::pair<std::string, std::string>> pendingLogs;
    {
        std::lock_guard<std::mutex> lock(m_logQueueMutex);
        if (!m_frontendReady.load(std::memory_order_acquire)) return;
        pendingLogs.swap(m_logQueue);
    }

    for (const auto& [msg, level] : pendingLogs) {
        std::string json = "{\"type\":\"log\",\"level\":\"" + level + "\",\"message\":\"";
        for (char c : msg) {
            switch (c) {
                case '"':  json += "\\\""; break;
                case '\\': json += "\\\\"; break;
                case '\n': json += "\\n";  break;
                case '\r': json += "\\r";  break;
                case '\t': json += "\\t";  break;
                default:   json += c;      break;
            }
        }
        json += "\"}";
        PostJson(json);
    }
}

void AppHost::ShowToast(const std::string& message,
                        const std::string& level,
                        int durationMs) {
    if (!IsFrontendReady()) return;

    std::string json = "{\"type\":\"toast_notification\",\"message\":\"";

    for (char c : message) {
        switch (c) {
            case '"':  json += "\\\""; break;
            case '\\': json += "\\\\"; break;
            case '\n': json += "\\n";  break;
            case '\r': json += "\\r";  break;
            case '\t': json += "\\t";  break;
            default:   json += c;      break;
        }
    }

    json += "\",\"level\":\"" + level + "\",\"duration\":" + std::to_string(durationMs) + "}";
    PostJson(json);
}

void AppHost::SetAppTheme(HWND hwnd, ComPtr<ICoreWebView2Controller> controller, bool isDark) {
    if (hwnd) {
        BOOL dark = isDark ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    }
    if (controller) {
        ComPtr<ICoreWebView2Controller2> controller2;
        if (SUCCEEDED(controller.As(&controller2))) {
            COREWEBVIEW2_COLOR color = isDark ?
                COREWEBVIEW2_COLOR{ 255, 15, 17, 23 } :
                COREWEBVIEW2_COLOR{ 255, 248, 250, 252 };
            controller2->put_DefaultBackgroundColor(color);
        }
    }
}

void PostJson(const std::string& json) {
    AppHost::Get().PostJson(json);
}

void LogToFrontend(const std::string& msg, const std::string& level) {
    AppHost::Get().LogToFrontend(msg, level);
}
