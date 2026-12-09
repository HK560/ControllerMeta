#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <winsvc.h>

#include <cwctype>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include <map>
#include <mutex>

#include "InputDiagnostics.h"

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "version.lib")

namespace {

using namespace rapidjson;
using Allocator = Document::AllocatorType;

struct ServiceProgressObservation {
    DWORD state = 0, processId = 0, checkPoint = 0;
    unsigned sampleCount = 0;
    ULONGLONG lastSampleMs = 0, lastProgressMs = 0, noProgressMs = 0;
    bool suspectedStalled = false;
};

// 服务是否处于过渡态（启动/停止/继续/暂停未完成）：此时重建运行库只会重复等待
// IPC，恢复流程必须让路，等状态稳定后再试。
bool IsServicePending(DWORD state) {
    return state == SERVICE_START_PENDING || state == SERVICE_STOP_PENDING ||
        state == SERVICE_CONTINUE_PENDING || state == SERVICE_PAUSE_PENDING;
}

void UpdateServiceProgress(const SERVICE_STATUS_PROCESS& status, ULONGLONG now,
    ServiceProgressObservation& observation) {
    // 长间隔、进程更换或检查点前进都结束旧观测，不能跨连接推断服务卡死。
    const bool reset = observation.sampleCount == 0 || now < observation.lastSampleMs ||
        now - observation.lastSampleMs > 30000 || observation.state != status.dwCurrentState ||
        observation.processId != status.dwProcessId || observation.checkPoint != status.dwCheckPoint;
    if (reset) {
        observation = {};
        observation.lastProgressMs = now;
    }
    observation.state = status.dwCurrentState;
    observation.processId = status.dwProcessId;
    observation.checkPoint = status.dwCheckPoint;
    observation.lastSampleMs = now;
    if (observation.sampleCount < 1000000) ++observation.sampleCount;
    const bool pending = IsServicePending(status.dwCurrentState);
    observation.noProgressMs = pending ? now - observation.lastProgressMs : 0;
    // 等待时限为零时仍至少观察五秒；只输出疑似结论，不自动操作服务。
    observation.suspectedStalled = pending && observation.sampleCount >= 2 &&
        observation.noProgressMs > std::max<ULONGLONG>(status.dwWaitHint, 5000);
}

const char* ServiceStateName(DWORD state) {
    switch (state) {
    case SERVICE_STOPPED: return "stopped";
    case SERVICE_START_PENDING: return "start_pending";
    case SERVICE_STOP_PENDING: return "stop_pending";
    case SERVICE_RUNNING: return "running";
    case SERVICE_CONTINUE_PENDING: return "continue_pending";
    case SERVICE_PAUSE_PENDING: return "pause_pending";
    case SERVICE_PAUSED: return "paused";
    default: return "unknown";
    }
}

void AddServiceProgress(Value& service, const std::wstring& name,
    const SERVICE_STATUS_PROCESS& status, Allocator& allocator) {
    static std::mutex mutex;
    static std::map<std::wstring, ServiceProgressObservation> observations;
    ServiceProgressObservation snapshot;
    {
        std::lock_guard lock(mutex);
        // 极端服务命名环境也保持内存有界；锁内只维护数值观测，不查询系统或序列化。
        if (!observations.contains(name) && observations.size() >= 16) observations.erase(observations.begin());
        auto& observation = observations[name];
        UpdateServiceProgress(status, GetTickCount64(), observation);
        snapshot = observation;
    }
    service.AddMember("stateName", Value(ServiceStateName(status.dwCurrentState), allocator), allocator);
    service.AddMember("checkPoint", static_cast<unsigned>(status.dwCheckPoint), allocator);
    service.AddMember("waitHintMs", static_cast<unsigned>(status.dwWaitHint), allocator);
    service.AddMember("observationCount", snapshot.sampleCount, allocator);
    service.AddMember("observedNoProgressMs", static_cast<uint64_t>(snapshot.noProgressMs), allocator);
    service.AddMember("suspectedStalled", snapshot.suspectedStalled, allocator);
}

Value Utf8(const wchar_t* text, Allocator& allocator) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return Value("", allocator);
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
    return Value(result.c_str(), allocator);
}

Value FileVersion(const wchar_t* path, Allocator& allocator) {
    Value result(kObjectType);
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path, &ignored);
    DWORD error = size ? ERROR_SUCCESS : GetLastError();
    if (size && size <= 1024 * 1024) {
        std::vector<BYTE> buffer(size);
        if (GetFileVersionInfoW(path, 0, size, buffer.data())) {
            VS_FIXEDFILEINFO* info = nullptr;
            UINT length = 0;
            if (VerQueryValueW(buffer.data(), L"\\", reinterpret_cast<void**>(&info), &length) &&
                info && length >= sizeof(*info)) {
                char version[64];
                snprintf(version, sizeof(version), "%u.%u.%u.%u",
                    HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
                    HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
                result.AddMember("version", Value(version, allocator), allocator);
                error = ERROR_SUCCESS;
            } else {
                error = ERROR_RESOURCE_DATA_NOT_FOUND;
            }
        } else {
            error = GetLastError();
        }
    } else if (size) {
        error = ERROR_BUFFER_OVERFLOW;
    }
    result.AddMember("error", static_cast<unsigned>(error), allocator);
    return result;
}

Value LoadedModules(Allocator& allocator) {
    Value result(kObjectType), modules(kArrayType);
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    DWORD error = snapshot == INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W entry = {};
        entry.dwSize = sizeof(entry);
        if (Module32FirstW(snapshot, &entry)) {
            do {
                std::wstring name(entry.szModule);
                for (auto& c : name) c = static_cast<wchar_t>(std::towlower(c));
                // 同时记录代理 DLL 与 Steam 注入模块，路径比文件名更能说明实际加载来源。
                if (name != L"gameinput.dll" && name != L"gameinputredist.dll" &&
                    name != L"xinput1_4.dll" && name != L"xinput1_3.dll" && name != L"xinput9_1_0.dll" &&
                    name != L"gameoverlayrenderer64.dll" && name != L"gameoverlayrenderer.dll") continue;
                Value module = FileVersion(entry.szExePath, allocator);
                module.AddMember("name", Utf8(entry.szModule, allocator), allocator);
                module.AddMember("path", Utf8(entry.szExePath, allocator), allocator);
                modules.PushBack(module, allocator);
            } while (Module32NextW(snapshot, &entry));
            const DWORD lastError = GetLastError();
            if (lastError != ERROR_NO_MORE_FILES) error = lastError;
        } else {
            error = GetLastError();
        }
        CloseHandle(snapshot);
    }
    result.AddMember("error", static_cast<unsigned>(error), allocator);
    result.AddMember("entries", modules, allocator);
    return result;
}

Value GameInputServices(Allocator& allocator) {
    Value result(kObjectType), services(kArrayType);
    const SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ENUMERATE_SERVICE);
    DWORD error = manager ? ERROR_SUCCESS : GetLastError();
    if (manager) {
        DWORD needed = 0, count = 0, resume = 0;
        const BOOL initial = EnumServicesStatusExW(manager, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL,
            nullptr, 0, &needed, &count, &resume, nullptr);
        error = initial ? ERROR_SUCCESS : GetLastError();
        if (error == ERROR_MORE_DATA && needed <= 1024 * 1024) {
            // 只进行一次有界快照；权限失败或服务列表变化直接记录错误，不重试循环。
            std::vector<BYTE> buffer(static_cast<size_t>(needed) + 16384);
            resume = 0;
            if (EnumServicesStatusExW(manager, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL,
                    buffer.data(), static_cast<DWORD>(buffer.size()), &needed, &count, &resume, nullptr)) {
                error = ERROR_SUCCESS;
                const auto* entries = reinterpret_cast<const ENUM_SERVICE_STATUS_PROCESSW*>(buffer.data());
                for (DWORD i = 0; i < count; ++i) {
                    std::wstring name(entries[i].lpServiceName);
                    for (auto& c : name) c = static_cast<wchar_t>(std::towlower(c));
                    if (name.find(L"gameinput") == std::wstring::npos) continue;
                    const auto& status = entries[i].ServiceStatusProcess;
                    Value service(kObjectType);
                    service.AddMember("name", Utf8(entries[i].lpServiceName, allocator), allocator);
                    service.AddMember("displayName", Utf8(entries[i].lpDisplayName, allocator), allocator);
                    service.AddMember("state", static_cast<unsigned>(status.dwCurrentState), allocator);
                    service.AddMember("processId", static_cast<unsigned>(status.dwProcessId), allocator);
                    service.AddMember("win32ExitCode", static_cast<unsigned>(status.dwWin32ExitCode), allocator);
                    service.AddMember("serviceExitCode", static_cast<unsigned>(status.dwServiceSpecificExitCode), allocator);
                    AddServiceProgress(service, name, status, allocator);
                    const SC_HANDLE handle = OpenServiceW(manager, entries[i].lpServiceName, SERVICE_QUERY_CONFIG);
                    DWORD configError = handle ? ERROR_SUCCESS : GetLastError();
                    if (handle) {
                        DWORD configSize = 0;
                        QueryServiceConfigW(handle, nullptr, 0, &configSize);
                        configError = GetLastError();
                        if (configError == ERROR_INSUFFICIENT_BUFFER && configSize <= 65536) {
                            std::vector<BYTE> configBuffer(configSize);
                            auto* config = reinterpret_cast<QUERY_SERVICE_CONFIGW*>(configBuffer.data());
                            if (QueryServiceConfigW(handle, config, configSize, &configSize)) {
                                service.AddMember("startType", static_cast<unsigned>(config->dwStartType), allocator);
                                service.AddMember("binaryPath", Utf8(config->lpBinaryPathName, allocator), allocator);
                                configError = ERROR_SUCCESS;
                            } else {
                                configError = GetLastError();
                            }
                        }
                        CloseServiceHandle(handle);
                    }
                    service.AddMember("configError", static_cast<unsigned>(configError), allocator);
                    services.PushBack(service, allocator);
                }
            } else {
                error = GetLastError();
            }
        }
        CloseServiceHandle(manager);
    }
    result.AddMember("error", static_cast<unsigned>(error), allocator);
    result.AddMember("entries", services, allocator);
    return result;
}

} // namespace

GameInputServiceHealth EvaluateServiceHealth(unsigned currentState, unsigned queryError) {
    GameInputServiceHealth health;
    health.state = currentState;
    health.queryError = queryError;
    // 查询失败时服务状态未知：不能据此阻断重建，否则无权限或服务缺失的机器
    // 会永远失去恢复机会；错误码仍留在报告里供人工判断。
    health.recoveryAllowed = queryError != ERROR_SUCCESS || !IsServicePending(currentState);
    return health;
}

GameInputServiceHealth QueryGameInputServiceHealth() {
    const wchar_t* serviceName = GetModuleHandleW(L"GameInputRedist.dll")
        ? L"GameInputRedistService" : L"GameInputSvc";
    const SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!manager) return EvaluateServiceHealth(0, GetLastError());

    const SC_HANDLE service = OpenServiceW(manager, serviceName, SERVICE_QUERY_STATUS);
    GameInputServiceHealth health;
    if (service) {
        SERVICE_STATUS_PROCESS status = {};
        DWORD needed = 0;
        health = QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
                     reinterpret_cast<BYTE*>(&status), sizeof(status), &needed)
            ? EvaluateServiceHealth(status.dwCurrentState, ERROR_SUCCESS)
            : EvaluateServiceHealth(0, GetLastError());
        CloseServiceHandle(service);
    } else {
        health = EvaluateServiceHealth(0, GetLastError());
    }
    CloseServiceHandle(manager);
    return health;
}

rapidjson::Value CollectInputEnvironment(rapidjson::Document::AllocatorType& allocator) {
    using namespace rapidjson;
    Value result(kObjectType);
    OSVERSIONINFOW version = {};
    version.dwOSVersionInfoSize = sizeof(version);
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    const auto getVersion = reinterpret_cast<RtlGetVersionFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    const LONG status = getVersion ? getVersion(&version) : static_cast<LONG>(0xC0000002L);
    result.AddMember("osVersionStatus", static_cast<unsigned>(status), allocator);
    if (status == 0) {
        result.AddMember("osMajor", static_cast<unsigned>(version.dwMajorVersion), allocator);
        result.AddMember("osMinor", static_cast<unsigned>(version.dwMinorVersion), allocator);
        result.AddMember("osBuild", static_cast<unsigned>(version.dwBuildNumber), allocator);
    }
    result.AddMember("loadedModules", LoadedModules(allocator), allocator);
    result.AddMember("gameInputServices", GameInputServices(allocator), allocator);
    DWORD foregroundProcessId = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcessId);
    result.AddMember("foregroundProcessId", static_cast<unsigned>(foregroundProcessId), allocator);
    result.AddMember("processIsForeground", foregroundProcessId == GetCurrentProcessId(), allocator);
    result.AddMember("processId", static_cast<unsigned>(GetCurrentProcessId()), allocator);
    result.AddMember("pointerBits", static_cast<unsigned>(sizeof(void*) * 8), allocator);
    return result;
}
