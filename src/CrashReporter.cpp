#include "CrashReporter.h"
#include "BuildInfo.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <dbghelp.h>
#include <intrin.h>
#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <vector>

#ifndef BUILD_COMMIT_STR
#define BUILD_COMMIT_STR "unknown"
#endif
#ifndef BUILD_VARIANT_STR
#define BUILD_VARIANT_STR "unknown"
#endif

namespace fs = std::filesystem;
namespace {
constexpr wchar_t kObjectPrefix[] = L"Local\\ControllerMetaCrash_";
constexpr DWORD kDumpWaitMilliseconds = 10'000;
constexpr size_t kMaxDumpCount = 5;
constexpr uintmax_t kMaxDumpBytes = 200ull * 1024 * 1024;

struct SharedContext {
    volatile LONG notified;
    DWORD pid;
    DWORD tid;
    DWORD code;
    ULONG_PTR address;
    EXCEPTION_RECORD record;
    CONTEXT context;
    EXCEPTION_POINTERS pointers;
    ULONG_PTR pointersAddress;
};

class UniqueHandle {
public:
    UniqueHandle() = default;
    explicit UniqueHandle(HANDLE handle) : handle_(handle) {}
    ~UniqueHandle() { Reset(); }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    HANDLE Get() const { return handle_; }
    explicit operator bool() const { return handle_ && handle_ != INVALID_HANDLE_VALUE; }
    void Reset(HANDLE handle = nullptr) {
        if (*this) CloseHandle(handle_);
        handle_ = handle;
    }
private:
    HANDLE handle_{};
};

HANDLE g_mapping{};
HANDLE g_crashEvent{};
HANDLE g_doneEvent{};
HANDLE g_shutdownEvent{};
SharedContext* g_shared{};
std::wstring g_crashDir;
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter{};
std::terminate_handler g_previousTerminate{};
bool g_handlersInstalled{};

std::string WideToUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int length = WideCharToMultiByte(
        CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<size_t>(length), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length, nullptr, nullptr);
    return result;
}

std::wstring Utf8ToWide(const char* value) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, value, -1, nullptr, 0);
    if (length <= 1) return {};
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value, -1, result.data(), length);
    result.resize(static_cast<size_t>(length - 1));
    return result;
}

bool GenerateToken(std::wstring& token) {
    unsigned char random[16]{};
    if (BCryptGenRandom(nullptr, random, sizeof(random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return false;
    wchar_t buffer[33]{};
    for (size_t i = 0; i < sizeof(random); ++i) {
        swprintf_s(buffer + i * 2, 3, L"%02X", random[i]);
    }
    token = buffer;
    return true;
}

LONG WINAPI UnhandledException(EXCEPTION_POINTERS* exception) {
    if (!g_shared || InterlockedCompareExchange(&g_shared->notified, 1, 0) != 0) {
        return EXCEPTION_EXECUTE_HANDLER;
    }
    g_shared->pid = GetCurrentProcessId();
    g_shared->tid = GetCurrentThreadId();
    if (exception && exception->ExceptionRecord) {
        CopyMemory(&g_shared->record, exception->ExceptionRecord, sizeof(g_shared->record));
        g_shared->code = exception->ExceptionRecord->ExceptionCode;
        g_shared->address = reinterpret_cast<ULONG_PTR>(exception->ExceptionRecord->ExceptionAddress);
    } else {
        g_shared->code = 0xE0000001u;
        g_shared->record.ExceptionCode = g_shared->code;
        g_shared->record.ExceptionAddress = _ReturnAddress();
        g_shared->address = reinterpret_cast<ULONG_PTR>(g_shared->record.ExceptionAddress);
        RtlCaptureContext(&g_shared->context);
    }
    if (exception && exception->ContextRecord) {
        CopyMemory(&g_shared->context, exception->ContextRecord, sizeof(g_shared->context));
    }
    MemoryBarrier();
    if (g_crashEvent) {
        SetEvent(g_crashEvent);
        WaitForSingleObject(g_doneEvent, kDumpWaitMilliseconds);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

void TerminateHandler() {
    UnhandledException(nullptr);
    TerminateProcess(GetCurrentProcess(), 3);
}

bool WritePendingSidecar(const fs::path& path, const SharedContext& context, const fs::path& dumpPath) {
    rapidjson::Document document;
    document.SetObject();
    auto& allocator = document.GetAllocator();
    document.AddMember("schemaVersion", 1, allocator);
    document.AddMember("appVersion", rapidjson::Value(APP_VERSION_STR, allocator), allocator);
    document.AddMember("appBuild", APP_VERSION_BUILD, allocator);
    document.AddMember("buildTimestamp", rapidjson::Value(BUILD_TIMESTAMP_STR, allocator), allocator);
    document.AddMember("commit", rapidjson::Value(BUILD_COMMIT_STR, allocator), allocator);
    document.AddMember("variant", rapidjson::Value(BUILD_VARIANT_STR, allocator), allocator);
    document.AddMember("pid", static_cast<unsigned>(context.pid), allocator);
    document.AddMember("tid", static_cast<unsigned>(context.tid), allocator);
    document.AddMember("exceptionCode", static_cast<unsigned>(context.code), allocator);
    document.AddMember("exceptionAddress", static_cast<uint64_t>(context.address), allocator);
    const std::string dumpUtf8 = WideToUtf8(dumpPath.wstring());
    rapidjson::Value dump;
    dump.SetString(dumpUtf8.c_str(), static_cast<rapidjson::SizeType>(dumpUtf8.size()), allocator);
    document.AddMember("dump", dump, allocator);
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    document.Accept(writer);
    FILE* file{};
    if (_wfopen_s(&file, path.c_str(), L"wb") != 0 || !file) return false;
    const bool written = fwrite(buffer.GetString(), 1, buffer.GetSize(), file) == buffer.GetSize();
    fclose(file);
    return written;
}

int RunHelper(int argc, wchar_t* argv[]) {
    if (argc < 8) return 2;
    const DWORD pid = wcstoul(argv[2], nullptr, 10);
    UniqueHandle parent(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid));
    UniqueHandle mapping(OpenFileMappingW(FILE_MAP_READ, FALSE, argv[3]));
    UniqueHandle crashEvent(OpenEventW(SYNCHRONIZE, FALSE, argv[4]));
    UniqueHandle doneEvent(OpenEventW(EVENT_MODIFY_STATE, FALSE, argv[5]));
    UniqueHandle shutdownEvent(OpenEventW(SYNCHRONIZE, FALSE, argv[6]));
    if (!parent || !mapping || !crashEvent || !doneEvent || !shutdownEvent) return 3;
    auto* context = static_cast<SharedContext*>(
        MapViewOfFile(mapping.Get(), FILE_MAP_READ, 0, 0, sizeof(SharedContext)));
    if (!context) return 4;
    const HANDLE waits[]{crashEvent.Get(), shutdownEvent.Get(), parent.Get()};
    const DWORD waitResult = WaitForMultipleObjects(3, waits, FALSE, INFINITE);
    if (waitResult != WAIT_OBJECT_0) {
        UnmapViewOfFile(context);
        return 0;
    }
    const fs::path directory(argv[7]);
    std::error_code error;
    fs::create_directories(directory, error);
    SYSTEMTIME time{};
    GetSystemTime(&time);
    const std::wstring version = Utf8ToWide(APP_VERSION_STR);
    wchar_t name[192]{};
    swprintf_s(name, L"ControllerMeta_%s_b%u_%04u%02u%02uT%02u%02u%02uZ_pid%u_tid%u_C%08X",
        version.c_str(), APP_VERSION_BUILD, time.wYear, time.wMonth, time.wDay, time.wHour,
        time.wMinute, time.wSecond, pid, context->tid, context->code);
    const fs::path dumpPath = directory / (std::wstring(name) + L".dmp");
    const fs::path temporaryPath = directory / (std::wstring(name) + L".tmp");
    bool wroteDump = false;
    UniqueHandle dumpFile(CreateFileW(temporaryPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (dumpFile) {
        auto* targetPointers = reinterpret_cast<EXCEPTION_POINTERS*>(context->pointersAddress);
        MINIDUMP_EXCEPTION_INFORMATION exceptionInfo{context->tid, targetPointers, TRUE};
        const auto dumpType = static_cast<MINIDUMP_TYPE>(
            MiniDumpNormal | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
        wroteDump = MiniDumpWriteDump(parent.Get(), pid, dumpFile.Get(), dumpType,
            &exceptionInfo, nullptr, nullptr) != FALSE;
        dumpFile.Reset();
        if (wroteDump) {
            wroteDump = MoveFileExW(temporaryPath.c_str(), dumpPath.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
        } else {
            DeleteFileW(temporaryPath.c_str());
        }
    }
    if (wroteDump) WritePendingSidecar(dumpPath.wstring() + L".pending.json", *context, dumpPath);
    SetEvent(doneEvent.Get());
    UnmapViewOfFile(context);
    return wroteDump ? 0 : 5;
}

void RemoveReport(const fs::path& dumpPath, std::error_code& error) {
    fs::remove(dumpPath, error);
    error.clear();
    fs::remove(dumpPath.wstring() + L".json", error);
    error.clear();
    fs::remove(dumpPath.wstring() + L".pending.json", error);
    error.clear();
}

void RotateReports(const fs::path& directory) {
    std::error_code error;
    std::vector<fs::path> dumps;
    for (fs::directory_iterator it(directory, error), end; it != end && !error; it.increment(error)) {
        if (it->is_regular_file(error) && it->path().extension() == L".dmp") dumps.push_back(it->path());
        error.clear();
    }
    std::sort(dumps.begin(), dumps.end(), [](const fs::path& left, const fs::path& right) {
        std::error_code leftError;
        std::error_code rightError;
        const auto leftTime = fs::last_write_time(left, leftError);
        const auto rightTime = fs::last_write_time(right, rightError);
        if (!leftError && !rightError && leftTime != rightTime) return leftTime < rightTime;
        return left < right;
    });
    while (dumps.size() > kMaxDumpCount) {
        RemoveReport(dumps.front(), error);
        dumps.erase(dumps.begin());
    }
    uintmax_t totalBytes{};
    for (const auto& dump : dumps) {
        const uintmax_t size = fs::file_size(dump, error);
        if (!error) totalBytes += size;
        error.clear();
    }
    while (totalBytes > kMaxDumpBytes && !dumps.empty()) {
        const uintmax_t size = fs::file_size(dumps.front(), error);
        if (!error) totalBytes -= size;
        error.clear();
        RemoveReport(dumps.front(), error);
        dumps.erase(dumps.begin());
    }
}
} // namespace

namespace CrashReporter {
std::optional<int> TryRunHandlerMode(int argc, wchar_t* argv[]) {
    if (argc > 1 && wcscmp(argv[1], L"--crash-handler") == 0) return RunHelper(argc, argv);
    return std::nullopt;
}

bool Initialize(const std::wstring& appDataDir) {
    g_crashDir = appDataDir + L"\\crashes";
    if (!CreateDirectoryW(g_crashDir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    std::wstring token;
    if (!GenerateToken(token)) return false;
    const std::wstring base = std::wstring(kObjectPrefix) + token;
    const std::wstring mappingName = base + L"_map";
    const std::wstring crashEventName = base + L"_crash";
    const std::wstring doneEventName = base + L"_done";
    const std::wstring shutdownEventName = base + L"_shutdown";
    g_mapping = CreateFileMappingW(
        INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(SharedContext), mappingName.c_str());
    g_crashEvent = CreateEventW(nullptr, TRUE, FALSE, crashEventName.c_str());
    g_doneEvent = CreateEventW(nullptr, TRUE, FALSE, doneEventName.c_str());
    g_shutdownEvent = CreateEventW(nullptr, TRUE, FALSE, shutdownEventName.c_str());
    if (!g_mapping || !g_crashEvent || !g_doneEvent || !g_shutdownEvent) {
        Shutdown();
        return false;
    }
    g_shared = static_cast<SharedContext*>(
        MapViewOfFile(g_mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedContext)));
    if (!g_shared) {
        Shutdown();
        return false;
    }
    ZeroMemory(g_shared, sizeof(*g_shared));
    g_shared->pointers.ExceptionRecord = &g_shared->record;
    g_shared->pointers.ContextRecord = &g_shared->context;
    g_shared->pointersAddress = reinterpret_cast<ULONG_PTR>(&g_shared->pointers);
    wchar_t executable[MAX_PATH]{};
    const DWORD executableLength = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (executableLength == 0 || executableLength >= MAX_PATH) {
        Shutdown();
        return false;
    }
    const std::wstring command = L"\"" + std::wstring(executable) + L"\" --crash-handler "
        + std::to_wstring(GetCurrentProcessId()) + L" \"" + mappingName + L"\" \""
        + crashEventName + L"\" \"" + doneEventName + L"\" \"" + shutdownEventName
        + L"\" \"" + g_crashDir + L"\"";
    std::vector<wchar_t> commandBuffer(command.begin(), command.end());
    commandBuffer.push_back(L'\0');
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, commandBuffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
            nullptr, nullptr, &startup, &process)) {
        Shutdown();
        return false;
    }
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    g_previousFilter = SetUnhandledExceptionFilter(UnhandledException);
    g_previousTerminate = std::set_terminate(TerminateHandler);
    g_handlersInstalled = true;
    return true;
}

void Shutdown() {
    if (g_handlersInstalled) {
        SetUnhandledExceptionFilter(g_previousFilter);
        std::set_terminate(g_previousTerminate);
    }
    if (g_shutdownEvent) SetEvent(g_shutdownEvent);
    if (g_shared) UnmapViewOfFile(g_shared);
    if (g_mapping) CloseHandle(g_mapping);
    if (g_crashEvent) CloseHandle(g_crashEvent);
    if (g_doneEvent) CloseHandle(g_doneEvent);
    if (g_shutdownEvent) CloseHandle(g_shutdownEvent);
    g_shared = nullptr;
    g_mapping = nullptr;
    g_crashEvent = nullptr;
    g_doneEvent = nullptr;
    g_shutdownEvent = nullptr;
    g_previousFilter = nullptr;
    g_previousTerminate = nullptr;
    g_handlersInstalled = false;
}

DiscoveryResult ConsumePendingReports(const std::wstring& appDataDir) {
    DiscoveryResult result;
    const fs::path directory = fs::path(appDataDir) / L"crashes";
    std::error_code error;
    if (!fs::is_directory(directory, error)) return result;
    RotateReports(directory);
    fs::file_time_type newestTime{};
    bool hasNewest{};
    for (fs::directory_iterator it(directory, error), end; it != end && !error; it.increment(error)) {
        const std::wstring path = it->path().wstring();
        constexpr size_t suffixLength = 13;
        if (!it->is_regular_file(error) || path.size() < suffixLength || !path.ends_with(L".pending.json")) {
            error.clear();
            continue;
        }
        const std::wstring dumpPath = path.substr(0, path.size() - suffixLength);
        const fs::path consumedPath = dumpPath + L".json";
        if (MoveFileExW(it->path().c_str(), consumedPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            ++result.count;
            const auto writeTime = fs::last_write_time(fs::path(dumpPath), error);
            if (error && !hasNewest) {
                result.newestPath = dumpPath;
            } else if (!error && (!hasNewest || writeTime > newestTime)) {
                newestTime = writeTime;
                result.newestPath = dumpPath;
                hasNewest = true;
            }
            error.clear();
        }
    }
    return result;
}
} // namespace CrashReporter
