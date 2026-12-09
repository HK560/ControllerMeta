#include "Utils.h"
#include <shellapi.h>
#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <mmsystem.h>
#pragma comment(lib, "Winmm.lib")
#pragma comment(lib, "Shell32.lib")

#ifdef NDEBUG
#include "generated/frontend_resources.h"
#endif

extern bool g_highResTimerActive;

std::wstring GetExeDirectory() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path);
    size_t pos = dir.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? dir.substr(0, pos) : dir;
}

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), len);
    return w;
}

std::wstring ExtractUrlOrigin(const std::wstring& url) {
    const size_t schemeEnd = url.find(L"://");
    if (schemeEnd == std::wstring::npos || schemeEnd == 0) {
        return {};
    }

    const size_t authorityStart = schemeEnd + 3;
    const size_t authorityEnd = url.find_first_of(L"/?#", authorityStart);
    const std::wstring authority = url.substr(
        authorityStart,
        authorityEnd == std::wstring::npos ? std::wstring::npos : authorityEnd - authorityStart);
    if (authority.empty()) {
        return {};
    }

    std::wstring origin = url.substr(0, authorityStart) + authority;
    std::transform(origin.begin(), origin.end(), origin.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return origin;
}

bool StartsWithCaseInsensitive(const std::wstring& value, const std::wstring& prefix) {
    if (value.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        const wchar_t left = static_cast<wchar_t>(std::towlower(value[i]));
        const wchar_t right = static_cast<wchar_t>(std::towlower(prefix[i]));
        if (left != right) {
            return false;
        }
    }
    return true;
}

namespace {
std::wstring AlternateLoopbackOrigin(const std::wstring& origin) {
    const std::wstring localhostHost = L"://localhost";
    const std::wstring loopbackHost = L"://127.0.0.1";

    size_t position = origin.find(localhostHost);
    if (position != std::wstring::npos) {
        return origin.substr(0, position) + loopbackHost +
               origin.substr(position + localhostHost.size());
    }

    position = origin.find(loopbackHost);
    if (position != std::wstring::npos) {
        return origin.substr(0, position) + localhostHost +
               origin.substr(position + loopbackHost.size());
    }

    return {};
}
} // namespace

bool IsSameOriginAllowingLoopback(const std::wstring& left, const std::wstring& right) {
    const std::wstring leftOrigin = ExtractUrlOrigin(left);
    const std::wstring rightOrigin = ExtractUrlOrigin(right);
    if (leftOrigin.empty() || rightOrigin.empty()) {
        return false;
    }
    if (leftOrigin == rightOrigin) {
        return true;
    }

    const std::wstring alternate = AlternateLoopbackOrigin(rightOrigin);
    return !alternate.empty() && leftOrigin == alternate;
}

bool IsAllowedExternalUrl(const std::wstring& url) {
    constexpr size_t kMaxExternalUrlLength = 2048;
    if (url.empty() || url.size() > kMaxExternalUrlLength) {
        return false;
    }

    for (const wchar_t ch : url) {
        if (ch < 0x20 || ch == 0x7f) {
            return false;
        }
    }

    return StartsWithCaseInsensitive(url, L"https://") ||
           StartsWithCaseInsensitive(url, L"http://");
}

bool OpenExternalUrl(const std::wstring& url) {
    if (!IsAllowedExternalUrl(url)) {
        return false;
    }

    const HINSTANCE result = ShellExecuteW(
        nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}

bool OpenDirectoryInExplorer(const std::wstring& dirPath) {
    DWORD errorCode = ERROR_SUCCESS;
    if (!EnsureDirectoryExists(dirPath, errorCode)) {
        return false;
    }

    const HINSTANCE result = ShellExecuteW(
        nullptr, L"open", dirPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}

bool EnsureDirectoryExists(const std::wstring& path, DWORD& errorCode) noexcept {
    errorCode = ERROR_SUCCESS;
    if (path.empty()) {
        errorCode = ERROR_INVALID_NAME;
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(path, ec);

    // 以属性为准，而不是只看 create_directories 的结果：目录已存在时它返回 false
    // 且 ec 为空（MSVC 先查属性、不尝试创建），必须由"存在即成功"判定；这也顺带
    // 容忍并发创建的竞态。路径被同名文件占用时它只会给出 ERROR_ALREADY_EXISTS，
    // 对用户来说真正的原因是这里存在一个文件。
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
            return true;
        }
        errorCode = ERROR_DIRECTORY;
        return false;
    }

    // 目录确实不存在：filesystem 只在 system_category 下给出 Win32 错误码，
    // 其它分类（如 errno）改用属性查询留下的 GetLastError，避免误导 FormatMessageW。
    errorCode = (ec && ec.category() == std::system_category())
        ? static_cast<DWORD>(ec.value())
        : GetLastError();
    return false;
}

bool EnsureResourceFile(int resourceId, const std::wstring& filename, unsigned int expectedSize) {
    std::error_code ec;
    if (std::filesystem::exists(filename, ec)) {
        if (expectedSize == 0) {
            return true;
        }

        const auto currentSize = std::filesystem::file_size(filename, ec);
        if (!ec && currentSize == expectedSize) {
            return true;
        }
        ec.clear();
    }

    const std::filesystem::path outputPath(filename);
    if (!outputPath.parent_path().empty()) {
        std::filesystem::create_directories(outputPath.parent_path(), ec);
        if (ec) return false;
    }

    HRSRC hRes = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!hRes) return false;

    HGLOBAL hMem = LoadResource(nullptr, hRes);
    if (!hMem) return false;

    DWORD size = SizeofResource(nullptr, hRes);
    void* data = LockResource(hMem);
    if (!data || size == 0) return false;

    HANDLE hFile = CreateFileW(filename.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    WriteFile(hFile, data, size, &written, nullptr);
    CloseHandle(hFile);

    return (written == size);
}

bool EnsureEmbeddedFrontendAssets(const std::wstring& rootDir) {
#ifdef NDEBUG
    DWORD directoryError = ERROR_SUCCESS;
    if (!EnsureDirectoryExists(rootDir, directoryError)) return false;

    bool ok = true;
    for (const auto& resource : kEmbeddedFrontendResources) {
        const auto target = (std::filesystem::path(rootDir) / resource.relativePath).wstring();
        if (!EnsureResourceFile(resource.resourceId, target, resource.sizeBytes)) {
            ok = false;
        }
    }

    return ok && std::filesystem::exists(std::filesystem::path(rootDir) / L"index.html");
#else
    (void)rootDir;
    return true;
#endif
}

void CleanupStaleFrontendAssets(const std::wstring& frontendRoot,
                                const std::wstring& currentDir) {
    std::error_code ec;
    const std::filesystem::path root(frontendRoot);
    const std::filesystem::path current(currentDir);
    if (!std::filesystem::is_directory(root, ec)) {
        return;
    }

    for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
        if (ec) {
            return;
        }
        if (entry.is_directory(ec) && entry.path() != current) {
            ec.clear();
            std::filesystem::remove_all(entry.path(), ec);
        }
        ec.clear();
    }
}

void SetHighResTimer(bool enable) {
    if (enable && !g_highResTimerActive) {
        timeBeginPeriod(1);
        g_highResTimerActive = true;
    } else if (!enable && g_highResTimerActive) {
        timeEndPeriod(1);
        g_highResTimerActive = false;
    }
}
