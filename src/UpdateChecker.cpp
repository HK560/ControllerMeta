#include "UpdateChecker.h"

#include <windows.h>
#include <tlhelp32.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cwctype>
#include <filesystem>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

#include "BuildInfo.h"
#include "FileDigest.h"
#include "ISteamService.h"
#include "Logger.h"
#include "UpdateInstaller.h"

#pragma comment(lib, "Winhttp.lib")

using namespace rapidjson;

extern HWND g_hwnd;
extern void RequestAppExit();

namespace {

constexpr wchar_t kGitHubApiHost[] = L"api.github.com";
constexpr wchar_t kGitHubReleasePath[] = L"/repos/HK560/ControllerMeta/releases/latest";
constexpr wchar_t kMirrorPrefix[] = L"https://ghfast.top/";
constexpr size_t kDownloadBufferSize = 64 * 1024;
constexpr int kMaxRedirects = 6;

enum class UpdateDownloadState {
    idle,
    downloading,
    ready,
    applying,
};

struct UpdateContext {
    std::mutex mutex;
    UpdateDownloadState state = UpdateDownloadState::idle;
    UpdateInfo candidate;
    std::wstring verifiedPath;
    uint64_t generation = 0;
    std::shared_ptr<std::atomic_bool> cancelToken;
};

struct InternetHandle {
    HINTERNET value = nullptr;

    InternetHandle() = default;
    explicit InternetHandle(HINTERNET handle) : value(handle) {}
    ~InternetHandle() {
        if (value) WinHttpCloseHandle(value);
    }
    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;
    InternetHandle(InternetHandle&& other) noexcept : value(std::exchange(other.value, nullptr)) {}
    explicit operator bool() const { return value != nullptr; }
};

struct FileHandle {
    HANDLE value = INVALID_HANDLE_VALUE;

    explicit FileHandle(HANDLE handle) : value(handle) {}
    ~FileHandle() {
        if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
    explicit operator bool() const { return value != INVALID_HANDLE_VALUE; }
    void Close() {
        if (value != INVALID_HANDLE_VALUE) {
            CloseHandle(value);
            value = INVALID_HANDLE_VALUE;
        }
    }
};

struct ParsedUrl {
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
};

std::atomic<bool> g_updateCheckInProgress{false};
UpdateContext g_updateContext;

std::wstring Utf8ToWide(const std::string& value) {
    if (value.empty()) return {};
    const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0);
    if (required <= 0) return {};
    std::wstring result(static_cast<size_t>(required), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
            static_cast<int>(value.size()), result.data(), required) != required) return {};
    return result;
}

std::wstring ToLower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return value;
}

bool IsNewerVersion(const std::string& local, const std::string& remote) {
    auto parse = [](const std::string& version, int& major, int& minor, int& patch) {
        const char* cursor = version.c_str();
        if (*cursor == 'v' || *cursor == 'V') ++cursor;
        major = minor = patch = 0;
        sscanf_s(cursor, "%d.%d.%d", &major, &minor, &patch);
    };
    int localMajor = 0, localMinor = 0, localPatch = 0;
    int remoteMajor = 0, remoteMinor = 0, remotePatch = 0;
    parse(local, localMajor, localMinor, localPatch);
    parse(remote, remoteMajor, remoteMinor, remotePatch);
    if (remoteMajor != localMajor) return remoteMajor > localMajor;
    if (remoteMinor != localMinor) return remoteMinor > localMinor;
    return remotePatch > localPatch;
}

void StoreTrustedCandidate(const UpdateInfo& info, bool hasUpdate) {
    std::lock_guard lock(g_updateContext.mutex);
    if (g_updateContext.state != UpdateDownloadState::idle) return;
    g_updateContext.candidate = hasUpdate ? info : UpdateInfo{};
}

bool ParseHttpsUrl(const std::wstring& url, ParsedUrl& parsed) {
    URL_COMPONENTSW components{};
    components.dwStructSize = sizeof(components);
    components.dwSchemeLength = static_cast<DWORD>(-1);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    components.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &components) ||
        components.nScheme != INTERNET_SCHEME_HTTPS || !components.lpszHostName) return false;
    parsed.host.assign(components.lpszHostName, components.dwHostNameLength);
    parsed.host = ToLower(std::move(parsed.host));
    parsed.path.assign(components.lpszUrlPath, components.dwUrlPathLength);
    if (components.lpszExtraInfo && components.dwExtraInfoLength > 0)
        parsed.path.append(components.lpszExtraInfo, components.dwExtraInfoLength);
    if (parsed.path.empty()) parsed.path = L"/";
    parsed.port = components.nPort;
    return true;
}

bool IsAllowedDownloadHost(const std::wstring& host, bool allowMirror) {
    if (host == L"github.com" || host == L"objects.githubusercontent.com" ||
        host == L"release-assets.githubusercontent.com") return true;
    constexpr wchar_t suffix[] = L".githubusercontent.com";
    if (host.size() > std::size(suffix) - 1 && host.ends_with(suffix)) return true;
    return allowMirror && host == L"ghfast.top";
}

std::wstring QueryHeaderString(HINTERNET request, DWORD query) {
    DWORD bytes = 0;
    WinHttpQueryHeaders(request, query, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &bytes, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || bytes < sizeof(wchar_t)) return {};
    std::vector<wchar_t> buffer(bytes / sizeof(wchar_t));
    if (!WinHttpQueryHeaders(request, query, WINHTTP_HEADER_NAME_BY_INDEX,
            buffer.data(), &bytes, WINHTTP_NO_HEADER_INDEX)) return {};
    return std::wstring(buffer.data());
}

bool QueryStatusCode(HINTERNET request, DWORD& statusCode) {
    DWORD size = sizeof(statusCode);
    return WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &size, WINHTTP_NO_HEADER_INDEX) != FALSE;
}

std::wstring CreateUniqueDownloadPath() {
    wchar_t tempDirectory[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, tempDirectory) == 0) return {};
    wchar_t tempPath[MAX_PATH]{};
    if (GetTempFileNameW(tempDirectory, L"CMD", 0, tempPath) == 0) return {};
    return tempPath;
}

bool ValidatePortableExecutable(const std::wstring& path, uint64_t expectedSize, std::string& error) {
    FileHandle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) {
        error = "Failed to open downloaded executable";
        return false;
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file.value, &fileSize) || fileSize.QuadPart <= 0 ||
        static_cast<uint64_t>(fileSize.QuadPart) != expectedSize) {
        error = "Downloaded executable size is invalid";
        return false;
    }

    IMAGE_DOS_HEADER dosHeader{};
    DWORD bytesRead = 0;
    if (!ReadFile(file.value, &dosHeader, sizeof(dosHeader), &bytesRead, nullptr) ||
        bytesRead != sizeof(dosHeader) || dosHeader.e_magic != IMAGE_DOS_SIGNATURE || dosHeader.e_lfanew <= 0) {
        error = "Downloaded file is not a valid PE executable";
        return false;
    }
    const uint64_t ntHeaderOffset = static_cast<uint64_t>(dosHeader.e_lfanew);
    if (ntHeaderOffset + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) > expectedSize) {
        error = "Downloaded PE header is outside the file";
        return false;
    }
    LARGE_INTEGER offset{};
    offset.QuadPart = dosHeader.e_lfanew;
    if (!SetFilePointerEx(file.value, offset, nullptr, FILE_BEGIN)) {
        error = "Failed to seek downloaded PE header";
        return false;
    }
    DWORD signature = 0;
    IMAGE_FILE_HEADER fileHeader{};
    if (!ReadFile(file.value, &signature, sizeof(signature), &bytesRead, nullptr) ||
        bytesRead != sizeof(signature) || signature != IMAGE_NT_SIGNATURE ||
        !ReadFile(file.value, &fileHeader, sizeof(fileHeader), &bytesRead, nullptr) ||
        bytesRead != sizeof(fileHeader)) {
        error = "Downloaded PE signature is invalid";
        return false;
    }
#ifdef _WIN64
    constexpr WORD expectedMachine = IMAGE_FILE_MACHINE_AMD64;
#else
    constexpr WORD expectedMachine = IMAGE_FILE_MACHINE_I386;
#endif
    if (fileHeader.Machine != expectedMachine) {
        error = "Downloaded executable architecture does not match this build";
        return false;
    }
    return true;
}

bool DownloadOneUrl(
    HINTERNET session,
    const std::wstring& initialUrl,
    bool allowMirror,
    const UpdateInfo& candidate,
    const std::shared_ptr<std::atomic_bool>& cancelToken,
    std::wstring& downloadedPath,
    std::string& error,
    bool& cancelled) {
    std::wstring currentUrl = initialUrl;
    for (int redirectCount = 0; redirectCount <= kMaxRedirects; ++redirectCount) {
        if (cancelToken->load(std::memory_order_acquire)) {
            cancelled = true;
            return false;
        }
        ParsedUrl parsed;
        if (!ParseHttpsUrl(currentUrl, parsed) || !IsAllowedDownloadHost(parsed.host, allowMirror)) {
            error = "Update URL or redirect host is not allowed";
            return false;
        }
        InternetHandle connection(WinHttpConnect(session, parsed.host.c_str(), parsed.port, 0));
        if (!connection) {
            error = "Failed to connect to update host";
            return false;
        }
        InternetHandle request(WinHttpOpenRequest(connection.value, L"GET", parsed.path.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        if (!request) {
            error = "Failed to create update request";
            return false;
        }
        DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
        if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.value, nullptr)) {
            error = "Failed to receive update response";
            return false;
        }
        DWORD statusCode = 0;
        if (!QueryStatusCode(request.value, statusCode)) {
            error = "Failed to read update HTTP status";
            return false;
        }
        if (statusCode == 301 || statusCode == 302 || statusCode == 303 ||
            statusCode == 307 || statusCode == 308) {
            currentUrl = QueryHeaderString(request.value, WINHTTP_QUERY_LOCATION);
            if (currentUrl.empty()) {
                error = "Update redirect is missing a destination";
                return false;
            }
            continue;
        }
        if (statusCode != 200) {
            error = "Update download returned HTTP " + std::to_string(statusCode);
            return false;
        }
        const std::wstring contentLength = QueryHeaderString(request.value, WINHTTP_QUERY_CONTENT_LENGTH);
        if (!contentLength.empty()) {
            try {
                if (std::stoull(contentLength) != candidate.downloadSize) {
                    error = "Update response size does not match release metadata";
                    return false;
                }
            } catch (...) {
                error = "Update response has an invalid Content-Length";
                return false;
            }
        }

        downloadedPath = CreateUniqueDownloadPath();
        if (downloadedPath.empty()) {
            error = "Failed to create a unique update file";
            return false;
        }
        FileHandle file(CreateFileW(downloadedPath.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file) {
            DeleteFileW(downloadedPath.c_str());
            downloadedPath.clear();
            error = "Failed to open the update destination";
            return false;
        }

        uint64_t totalRead = 0;
        int lastPercentage = -1;
        std::vector<BYTE> buffer(kDownloadBufferSize);
        while (true) {
            if (cancelToken->load(std::memory_order_acquire)) {
                cancelled = true;
                break;
            }
            DWORD bytesRead = 0;
            if (!WinHttpReadData(request.value, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead)) {
                error = "Network error while reading the update";
                break;
            }
            if (bytesRead == 0) break;
            if (totalRead > candidate.downloadSize || bytesRead > candidate.downloadSize - totalRead) {
                error = "Update response exceeds the expected size";
                break;
            }
            DWORD bytesWritten = 0;
            if (!WriteFile(file.value, buffer.data(), bytesRead, &bytesWritten, nullptr) ||
                bytesWritten != bytesRead) {
                error = "Failed to write the complete update file";
                break;
            }
            totalRead += bytesWritten;
            const int percentage = static_cast<int>((totalRead * 100) / candidate.downloadSize);
            if (percentage != lastPercentage) {
                lastPercentage = percentage;
                PostUpdateDownloadProgress(totalRead, candidate.downloadSize, percentage);
            }
        }
        if (cancelled || !error.empty() || totalRead != candidate.downloadSize) {
            if (!cancelled && error.empty()) error = "Downloaded byte count does not match release metadata";
            file.Close();
            DeleteFileW(downloadedPath.c_str());
            downloadedPath.clear();
            return false;
        }
        file.Close();
        std::string actualDigest;
        if (!ComputeFileSha256(downloadedPath, actualDigest, error) ||
            actualDigest != candidate.downloadDigest) {
            if (error.empty()) error = "Downloaded update SHA-256 does not match GitHub metadata";
            DeleteFileW(downloadedPath.c_str());
            downloadedPath.clear();
            return false;
        }
        if (!ValidatePortableExecutable(downloadedPath, candidate.downloadSize, error)) {
            DeleteFileW(downloadedPath.c_str());
            downloadedPath.clear();
            return false;
        }
        return true;
    }
    error = "Update download exceeded the redirect limit";
    return false;
}

std::wstring GetCurrentExecutablePath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    while (buffer.size() <= 32768) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size() - 1) return std::wstring(buffer.data(), length);
        buffer.resize(buffer.size() * 2);
    }
    return {};
}

void SerializeAndPost(Document& document) {
    StringBuffer buffer;
    Writer<StringBuffer> writer(buffer);
    document.Accept(writer);
    PostJsonSafe(buffer.GetString());
}

} // namespace

void TriggerUpdateCheck() {
    if (SteamService().IsSteamBuild()) {
        LogToFrontend("[Update] Skipped update check in Steam build.", "debug");
        PostUpdateResult("idle");
        return;
    }
    bool expected = false;
    if (!g_updateCheckInProgress.compare_exchange_strong(expected, true)) return;
    PostUpdateResult("checking");
    CheckUpdateAsync(APP_VERSION_STR, [](bool hasUpdate, UpdateInfo info, std::string error) {
        StoreTrustedCandidate(info, hasUpdate && error.empty());
        auto result = std::make_unique<UpdateCheckResult>(UpdateCheckResult{
            hasUpdate, std::move(info), std::move(error),
        });
        if (!PostMessage(g_hwnd, WM_APP + 1, 0, reinterpret_cast<LPARAM>(result.get()))) {
            SetUpdateCheckInProgress(false);
            return;
        }
        result.release();
    });
}

void SetUpdateCheckInProgress(bool inProgress) {
    g_updateCheckInProgress.store(inProgress, std::memory_order_release);
}

void CheckUpdateAsync(const std::string& currentVersion, UpdateCallback callback) {
    std::thread([currentVersion, callback = std::move(callback)]() {
        const auto fail = [&](const std::string& message) { callback(false, {}, message); };
        InternetHandle session(WinHttpOpen(L"ControllerMeta-UpdateChecker/2.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session) {
            fail("WinHttpOpen failed");
            return;
        }
        WinHttpSetTimeouts(session.value, 5000, 5000, 10000, 10000);
        InternetHandle connection(WinHttpConnect(session.value, kGitHubApiHost,
            INTERNET_DEFAULT_HTTPS_PORT, 0));
        if (!connection) {
            fail("WinHttpConnect failed");
            return;
        }
        InternetHandle request(WinHttpOpenRequest(connection.value, L"GET", kGitHubReleasePath, nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        if (!request) {
            fail("WinHttpOpenRequest failed");
            return;
        }
        WinHttpAddRequestHeaders(request.value,
            L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n",
            static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);
        if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.value, nullptr)) {
            fail("GitHub release request failed");
            return;
        }
        DWORD statusCode = 0;
        if (!QueryStatusCode(request.value, statusCode) || statusCode != 200) {
            fail("GitHub release request returned HTTP " + std::to_string(statusCode));
            return;
        }

        std::string responseBody;
        std::vector<char> buffer(kDownloadBufferSize);
        while (true) {
            DWORD bytesRead = 0;
            if (!WinHttpReadData(request.value, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead)) {
                fail("Failed to read GitHub release response");
                return;
            }
            if (bytesRead == 0) break;
            responseBody.append(buffer.data(), bytesRead);
        }

        Document document;
        document.Parse(responseBody.data(), responseBody.size());
        if (document.HasParseError() || !document.IsObject() ||
            !document.HasMember("tag_name") || !document["tag_name"].IsString()) {
            fail("GitHub release JSON is invalid");
            return;
        }

        UpdateInfo info;
        info.latestVersion = document["tag_name"].GetString();
        if (document.HasMember("html_url") && document["html_url"].IsString())
            info.releaseUrl = document["html_url"].GetString();
        if (document.HasMember("body") && document["body"].IsString())
            info.releaseNotes = document["body"].GetString();
        if (document.HasMember("published_at") && document["published_at"].IsString())
            info.publishedAt = document["published_at"].GetString();

        if (document.HasMember("assets") && document["assets"].IsArray()) {
            for (const auto& asset : document["assets"].GetArray()) {
                if (!asset.IsObject() || !asset.HasMember("name") || !asset["name"].IsString()) continue;
                const std::string assetName = asset["name"].GetString();
                if (assetName != "ControllerMeta.exe") continue;
                if (asset.HasMember("browser_download_url") && asset["browser_download_url"].IsString())
                    info.downloadUrl = asset["browser_download_url"].GetString();
                if (asset.HasMember("size") && asset["size"].IsUint64())
                    info.downloadSize = asset["size"].GetUint64();
                if (asset.HasMember("digest") && asset["digest"].IsString())
                    info.downloadDigest = NormalizeSha256Digest(asset["digest"].GetString());
                break;
            }
        }
        const bool hasUpdate = IsNewerVersion(currentVersion, info.latestVersion);
        callback(hasUpdate, std::move(info), "");
    }).detach();
}

void PostUpdateResult(const std::string& status, const UpdateInfo& info, const std::string& error) {
    Document document;
    document.SetObject();
    auto& allocator = document.GetAllocator();
    document.AddMember("type", "update_check_result", allocator);
    document.AddMember("status", Value(status.c_str(), allocator), allocator);
    if (status == "available") {
        document.AddMember("latestVersion", Value(info.latestVersion.c_str(), allocator), allocator);
        document.AddMember("currentVersion", Value(APP_VERSION_STR, allocator), allocator);
        document.AddMember("releaseUrl", Value(info.releaseUrl.c_str(), allocator), allocator);
        document.AddMember("releaseNotes", Value(info.releaseNotes.c_str(), allocator), allocator);
        document.AddMember("publishedAt", Value(info.publishedAt.c_str(), allocator), allocator);
        document.AddMember("downloadUrl", Value(info.downloadUrl.c_str(), allocator), allocator);
        document.AddMember("autoUpdateAvailable", info.CanAutoUpdate(), allocator);
    } else if (status == "up_to_date") {
        document.AddMember("currentVersion", Value(APP_VERSION_STR, allocator), allocator);
    } else if (status == "error") {
        document.AddMember("message", Value(error.c_str(), allocator), allocator);
    }
    SerializeAndPost(document);
}

void PostUpdateDownloadProgress(uint64_t downloaded, uint64_t total, int percentage) {
    Document document;
    document.SetObject();
    auto& allocator = document.GetAllocator();
    document.AddMember("type", "update_download_progress", allocator);
    document.AddMember("downloaded", downloaded, allocator);
    document.AddMember("total", total, allocator);
    document.AddMember("progress", percentage, allocator);
    SerializeAndPost(document);
}

void PostUpdateDownloadComplete() {
    Document document;
    document.SetObject();
    document.AddMember("type", "update_download_complete", document.GetAllocator());
    SerializeAndPost(document);
}

void PostUpdateDownloadCancelled() {
    Document document;
    document.SetObject();
    document.AddMember("type", "update_download_cancelled", document.GetAllocator());
    SerializeAndPost(document);
}

static void PostUpdateDownloadErrorWithCode(const std::string& error, const std::string& code) {
    Document document;
    document.SetObject();
    auto& allocator = document.GetAllocator();
    document.AddMember("type", "update_download_error", allocator);
    document.AddMember("error", Value(error.c_str(), allocator), allocator);
    if (!code.empty()) {
        document.AddMember("code", Value(code.c_str(), allocator), allocator);
    }
    SerializeAndPost(document);
}

void PostUpdateDownloadError(const std::string& error) {
    PostUpdateDownloadErrorWithCode(error, {});
}

static std::wstring NormalizeExecutablePathForComparison(const std::wstring& rawPath) {
    if (rawPath.empty()) {
        return {};
    }

    std::error_code ec;
    std::filesystem::path path(rawPath);
    std::filesystem::path canonical = std::filesystem::weakly_canonical(path, ec);
    std::wstring normalized = (ec ? path.lexically_normal() : canonical).native();
    std::replace(normalized.begin(), normalized.end(), L'/', L'\\');
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return normalized;
}

static std::wstring QueryProcessExecutablePath(DWORD pid) {
    HANDLE rawProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!rawProcess) {
        return {};
    }
    FileHandle process(rawProcess);

    std::wstring imagePath(MAX_PATH, L'\0');
    DWORD length = static_cast<DWORD>(imagePath.size());
    while (!QueryFullProcessImageNameW(process.value, 0, imagePath.data(), &length)) {
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || imagePath.size() >= 32768) {
            return {};
        }
        imagePath.resize(imagePath.size() * 2);
        length = static_cast<DWORD>(imagePath.size());
    }
    imagePath.resize(length);
    return imagePath;
}

// 检查同一可执行文件路径下是否存在其他正在运行的实例进程。
// 跳过当前进程自身及其直接子进程（如本实例拉起的 --crash-handler 辅助进程）。
static bool HasOtherRunningInstanceForExecutable(const std::wstring& executablePath) {
    const std::wstring targetPath = NormalizeExecutablePathForComparison(executablePath);
    const std::wstring targetFileName = std::filesystem::path(executablePath).filename().wstring();
    if (targetPath.empty() || targetFileName.empty()) {
        return false;
    }

    FileHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snapshot) {
        return false;
    }

    const DWORD currentPid = GetCurrentProcessId();
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot.value, &entry)) {
        return false;
    }

    do {
        if (entry.th32ProcessID == currentPid || entry.th32ParentProcessID == currentPid) {
            continue;
        }
        if (_wcsicmp(entry.szExeFile, targetFileName.c_str()) != 0) {
            continue;
        }

        const std::wstring imagePath = QueryProcessExecutablePath(entry.th32ProcessID);
        if (!imagePath.empty() && NormalizeExecutablePathForComparison(imagePath) == targetPath) {
            return true;
        }
    } while (Process32NextW(snapshot.value, &entry));

    return false;
}

void StartDownloadUpdateAsync(bool useMirror) {
    UpdateInfo candidate;
    uint64_t generation = 0;
    std::wstring stalePath;
    auto cancelToken = std::make_shared<std::atomic_bool>(false);
    std::string immediateError;
    {
        std::lock_guard lock(g_updateContext.mutex);
        if (g_updateContext.state == UpdateDownloadState::downloading) {
            immediateError = "Update download is already in progress";
        } else if (g_updateContext.state == UpdateDownloadState::applying) {
            immediateError = "Update installation is already in progress";
        } else if (!g_updateContext.candidate.CanAutoUpdate()) {
            immediateError = "This release does not provide verifiable automatic-update metadata";
        } else {
            candidate = g_updateContext.candidate;
            stalePath = std::move(g_updateContext.verifiedPath);
            g_updateContext.verifiedPath.clear();
            g_updateContext.state = UpdateDownloadState::downloading;
            g_updateContext.cancelToken = cancelToken;
            generation = ++g_updateContext.generation;
        }
    }
    if (!immediateError.empty()) {
        PostUpdateDownloadError(immediateError);
        return;
    }
    if (!stalePath.empty()) DeleteFileW(stalePath.c_str());

    std::thread([candidate = std::move(candidate), useMirror, generation, cancelToken]() {
        InternetHandle session(WinHttpOpen(L"ControllerMeta-Updater/2.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session) {
            {
                std::lock_guard lock(g_updateContext.mutex);
                if (g_updateContext.generation == generation) {
                    g_updateContext.state = UpdateDownloadState::idle;
                    g_updateContext.cancelToken.reset();
                }
            }
            PostUpdateDownloadError("Failed to initialize update download");
            return;
        }
        WinHttpSetTimeouts(session.value, 10000, 10000, 15000, 15000);

        const std::wstring officialUrl = Utf8ToWide(candidate.downloadUrl);
        std::vector<std::pair<std::wstring, bool>> urls;
        if (useMirror) urls.emplace_back(std::wstring(kMirrorPrefix) + officialUrl, true);
        urls.emplace_back(officialUrl, false);

        std::wstring downloadedPath;
        std::string error;
        bool cancelled = false;
        bool downloaded = false;
        for (const auto& [url, allowMirror] : urls) {
            error.clear();
            if (DownloadOneUrl(session.value, url, allowMirror, candidate, cancelToken,
                    downloadedPath, error, cancelled)) {
                downloaded = true;
                break;
            }
            if (cancelled) break;
            LogToFrontend("[Update] Download attempt failed: " + error, "warning");
        }

        bool publishComplete = false;
        bool publishCancelled = cancelled || cancelToken->load(std::memory_order_acquire);
        {
            std::lock_guard lock(g_updateContext.mutex);
            if (g_updateContext.generation != generation ||
                g_updateContext.state != UpdateDownloadState::downloading) {
                if (!downloadedPath.empty()) DeleteFileW(downloadedPath.c_str());
                return;
            }
            g_updateContext.cancelToken.reset();
            if (publishCancelled) {
                g_updateContext.state = UpdateDownloadState::idle;
            } else if (downloaded) {
                g_updateContext.verifiedPath = std::move(downloadedPath);
                g_updateContext.state = UpdateDownloadState::ready;
                publishComplete = true;
            } else {
                g_updateContext.state = UpdateDownloadState::idle;
            }
        }

        if (publishCancelled) {
            PostUpdateDownloadCancelled();
        } else if (publishComplete) {
            PostUpdateDownloadComplete();
        } else {
            PostUpdateDownloadError(error.empty() ? "Update download failed" : error);
        }
    }).detach();
}

void CancelDownloadUpdate() {
    std::shared_ptr<std::atomic_bool> cancelToken;
    {
        std::lock_guard lock(g_updateContext.mutex);
        if (g_updateContext.state != UpdateDownloadState::downloading) return;
        cancelToken = g_updateContext.cancelToken;
    }
    if (cancelToken) cancelToken->store(true, std::memory_order_release);
}

void ApplyUpdateAndRestart() {
    std::wstring verifiedPath;
    UpdateInfo candidate;
    {
        std::lock_guard lock(g_updateContext.mutex);
        if (g_updateContext.state != UpdateDownloadState::ready ||
            g_updateContext.verifiedPath.empty()) {
            PostUpdateDownloadError("No verified update package is ready to install");
            return;
        }
        verifiedPath = g_updateContext.verifiedPath;
        candidate = g_updateContext.candidate;
        g_updateContext.state = UpdateDownloadState::applying;
    }

    // 下载完成到用户点击安装之间文件可能被替换；安装前重新校验字节。
    std::string error;
    std::error_code sizeError;
    const auto currentSize = std::filesystem::file_size(verifiedPath, sizeError);
    if (sizeError || currentSize != candidate.downloadSize) {
        DeleteFileW(verifiedPath.c_str());
        {
            std::lock_guard lock(g_updateContext.mutex);
            g_updateContext.verifiedPath.clear();
            g_updateContext.state = UpdateDownloadState::idle;
        }
        PostUpdateDownloadError("Verified update package changed after download; please retry");
        return;
    }

    std::string actualDigest;
    if (!ComputeFileSha256(verifiedPath, actualDigest, error) ||
        actualDigest != candidate.downloadDigest) {
        DeleteFileW(verifiedPath.c_str());
        {
            std::lock_guard lock(g_updateContext.mutex);
            g_updateContext.verifiedPath.clear();
            g_updateContext.state = UpdateDownloadState::idle;
        }
        PostUpdateDownloadError("Verified update package changed after download; please retry");
        return;
    }

    const std::wstring currentExecutablePath = GetCurrentExecutablePath();
    if (!currentExecutablePath.empty() &&
        HasOtherRunningInstanceForExecutable(currentExecutablePath)) {
        {
            std::lock_guard lock(g_updateContext.mutex);
            g_updateContext.state = UpdateDownloadState::ready;
        }
        LogToFrontend(
            "[Update] Blocked update installation because another instance is running from the same executable.",
            "warn");
        PostUpdateDownloadErrorWithCode(
            "Another ControllerMeta instance is currently running. Please close all other instances before installing the update.",
            "other_instances_running");
        return;
    }

    if (currentExecutablePath.empty() ||
        !LaunchUpdateInstaller(verifiedPath, currentExecutablePath,
            candidate.downloadDigest, candidate.downloadSize, error)) {
        {
            std::lock_guard lock(g_updateContext.mutex);
            g_updateContext.state = UpdateDownloadState::ready;
        }
        PostUpdateDownloadError(error.empty() ? "Failed to prepare update installation" : error);
        return;
    }

    LogToFrontend("[Update] Verified updater helper launched; exiting normally.", "info");
    RequestAppExit();
}
