"""提取生产生命周期函数，使用真实 SDK 接口与阻塞 fake 验证线程边界。

运行：python scripts/test_gameinput_lifecycle.py
旧版反证：python scripts/test_gameinput_lifecycle.py --baseline
仅在临时目录编译；不加载 GameInput DLL、不查询或操作真实服务、不连接设备。
RunRecovery、设备回调和诊断均来自生产源码；只有 COM 与服务查询使用 fake。
覆盖 helper 的 reading 注册/注销与 teardown 排空屏障；不编译 provider。
"""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "packages/Microsoft.GameInput.3.2.138/native/include/GameInput.h"
CASES = (
    "blocked_create", "blocked_release", "blocked_register", "shutdown_callback",
    "logging_tail", "healthy_retry", "unsupported_runtime", "service_gate",
    "reading_drain", "reading_stop_after_drain", "reading_register_during_drain",
    "reading_register_race",
)


def extract(source, signature):
    # 项目顶层函数以独立的右花括号结束；若函数被删除，显式失败而不是跳过测试。
    start = source.index(signature)
    end = re.search(r"^}", source[start:], re.MULTILINE)
    if end is None:
        raise ValueError(f"Function end not found: {signature}")
    return source[start:start + end.end()] + "\n"


def defaults(sdk, interface):
    """从固定 SDK 声明生成未使用方法的桩，避免维护第二份接口契约。"""
    start = sdk.index(f"DECLARE_INTERFACE_IID_({interface},")
    body = sdk[start:sdk.index("\n};", start)]
    methods = []
    for match in re.finditer(
        r"IFACEMETHOD(?:_\(([^,]+),\s*(\w+)\)|\((\w+)\))\((.*?)\) PURE;",
        body, re.DOTALL,
    ):
        result, typed_name, name, parameters = match.groups()
        result = result or "HRESULT"
        value = "" if result == "void" else "return E_NOTIMPL;" if result == "HRESULT" else "return {};"
        methods.append(f"{result} STDMETHODCALLTYPE {typed_name or name}({parameters}) override {{ {value} }}")
    if not methods:
        raise ValueError(f"No SDK methods found: {interface}")
    return "\n".join(methods)


HARNESS = r'''
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <future>
#include <iostream>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "GameInputSdk.h"
#include "GamepadButtons.h"
#include "InputDiagnostics.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"
#include "LifecycleHelper.h"

using namespace GameInput::v3;
using namespace std::chrono_literals;
const GUID kTarget = {0x12345678, 1, 2, {3,4,5,6,7,8,9,10}};

void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

// 用事件精确确认进入阻塞调用；超时仅用于检测失败，不用 Sleep 猜测线程顺序。
struct Gate {
    bool enabled = false;
    bool entered = false;
    bool released = false;
    std::mutex mutex;
    std::condition_variable cv;
    void hit() {
        if (!enabled) return;
        std::unique_lock lock(mutex);
        entered = true;
        cv.notify_all();
        cv.wait(lock, [&] { return released; });
    }
    void wait() {
        require(waitFor(5s), "fake operation was never entered");
    }
    bool waitFor(std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex);
        return cv.wait_for(lock, timeout, [&] { return entered; });
    }
    void open() {
        std::lock_guard lock(mutex);
        released = true;
        cv.notify_all();
    }
    void signal() {
        std::lock_guard lock(mutex);
        entered = true;
        cv.notify_all();
    }
};
Gate createGate, releaseGate, registerGate, unregisterGate, logGate;
Gate readingDrainEntered, readingRegisterGate;
std::atomic<unsigned> creates{0}, releases{0}, healthQueries{0}, blockedLogs{0};
std::atomic<unsigned> readingRegisters{0}, readingUnregisters{0};
HRESULT createResult = S_OK;
GameInputServiceHealth serviceHealth;

GameInputServiceHealth QueryGameInputServiceHealth() {
    ++healthQueries;
    return serviceHealth;
}
void LogToFrontend(const std::string& message, const std::string& = "info") {
    if (message.find("Runtime rebuild paused:") != std::string::npos) ++blockedLogs;
    if (message.find("[GameInput][Recovery] Endpoint ") != std::string::npos) logGate.hit();
}

struct DeviceDefaults : IGameInputDevice {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override {
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    // DEVICE_DEFAULTS
};
struct FakeDevice : DeviceDefaults {
    GameInputDeviceInfo info = {};
    FakeDevice() {
        info.containerId = kTarget;
        info.vendorId = 0x045e;
        info.productId = 0x1234;
        info.supportedInput = GameInputKindGamepad;
        info.supportedRumbleMotors = static_cast<GameInputRumbleMotors>(15);
    }
    HRESULT STDMETHODCALLTYPE GetDeviceInfo(const GameInputDeviceInfo** out) override {
        *out = &info; return S_OK;
    }
    GameInputDeviceStatus STDMETHODCALLTYPE GetDeviceStatus() override { return GameInputDeviceConnected; }
    HRESULT STDMETHODCALLTYPE CreateInputMapper(IGameInputMapper** out) override {
        *out = nullptr; return E_NOTIMPL;
    }
} device;

struct RuntimeDefaults : IGameInput {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override {
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    // RUNTIME_DEFAULTS
};
struct FakeRuntime : RuntimeDefaults {
    GameInputDeviceCallback callback = nullptr;
    void* context = nullptr;
    bool emitDuringUnregister = false;
    bool publishOnProbe = false;
    std::atomic<ULONG> references{0};
    struct ReadingRegistration {
        GameInputReadingCallback callback;
        void* context;
        unsigned active = 0;
        bool retiring = false;
    };
    std::mutex readingMutex;
    std::condition_variable readingCv;
    std::map<GameInputCallbackToken, ReadingRegistration> readings;
    GameInputCallbackToken nextReadingToken = 2;
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    HRESULT STDMETHODCALLTYPE RegisterReadingCallback(IGameInputDevice*, GameInputKind,
        void* ctx, GameInputReadingCallback cb, GameInputCallbackToken* token) override {
        {
            std::lock_guard lock(readingMutex);
            *token = nextReadingToken++;
            readings.emplace(*token, ReadingRegistration{cb, ctx});
            ++readingRegisters;
        }
        readingRegisterGate.hit();
        return S_OK;
    }
    void emitReading(GameInputCallbackToken token) {
        GameInputReadingCallback cb;
        void* ctx;
        {
            std::lock_guard lock(readingMutex);
            auto& entry = readings.at(token);
            require(!entry.retiring, "fake dispatched a callback after unregister began");
            ++entry.active;
            cb = entry.callback;
            ctx = entry.context;
        }
        // 测试回调只验证 context 生命周期，不读取数据，因此无需伪造 reading。
        cb(token, ctx, nullptr);
        {
            std::lock_guard lock(readingMutex);
            --readings.at(token).active;
            readingCv.notify_all();
        }
    }
    HRESULT STDMETHODCALLTYPE RegisterDeviceCallback(IGameInputDevice*, GameInputKind,
        GameInputDeviceStatus, GameInputEnumerationKind, void* ctx,
        GameInputDeviceCallback cb, GameInputCallbackToken* token) override {
        context = ctx;
        callback = cb;
        *token = 1;
        registerGate.hit();
        return S_OK;
    }
    void emit() {
        require(callback != nullptr, "device callback not registered");
        callback(1, context, &device, 1, GameInputDeviceConnected, static_cast<GameInputDeviceStatus>(0));
    }
    bool STDMETHODCALLTYPE UnregisterCallback(GameInputCallbackToken token) override {
        if (token != 1) {
            std::unique_lock lock(readingMutex);
            if (!readings.contains(token)) return false;
            readings.at(token).retiring = true;
            readingDrainEntered.signal();
            readingCv.wait(lock, [&] { return readings.at(token).active == 0; });
            readings.erase(token);
            ++readingUnregisters;
            return true;
        }
        // 模拟在注销屏障返回前最后一个已调度的旧回调。
        if (emitDuringUnregister) emit();
        unregisterGate.hit();
        callback = nullptr;
        context = nullptr;
        return true;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentReading(GameInputKind, IGameInputDevice*, IGameInputReading** out) override {
        *out = nullptr;
        if (publishOnProbe) emit();
        return E_FAIL;
    }
    void STDMETHODCALLTYPE SetFocusPolicy(GameInputFocusPolicy) override {}
    ULONG STDMETHODCALLTYPE Release() override {
        ++releases;
        const auto remaining = --references;
        if (remaining == 0) releaseGate.hit();
        return remaining;
    }
} runtime;

extern "C" HRESULT __stdcall GameInputInitialize(REFIID, void** out) {
    ++creates;
    createGate.hit();
    if (SUCCEEDED(createResult)) runtime.AddRef();
    *out = SUCCEEDED(createResult) ? static_cast<IGameInput*>(&runtime) : nullptr;
    return createResult;
}

// PRODUCTION_FUNCTIONS

// 测试只提前等待任务结果，不改变生产的调度/停止行为。
void finishRecovery(GameInputHelper& helper) {
    // FINISH_RECOVERY
}

void expireThrottle(GameInputHelper& helper) {
    std::lock_guard lock(helper.m_mutex);
    helper.m_lastRecoveryStartMs = 0;
    helper.m_recoveryCooldownUntilMs = 0;
}

void responsiveQueries(GameInputHelper& helper, Gate& gate, std::future<void>& operation) {
    std::array<std::future<bool>, 3> queries = {
        std::async(std::launch::async, [&] { helper.GetRuntimeGeneration(); return true; }),
        std::async(std::launch::async, [&] { return helper.GetRumbleGeneration(kTarget) == 0; }),
        std::async(std::launch::async, [&] {
            rapidjson::Document report;
            report.Parse(helper.GetDiagnosticsJSON(kTarget).c_str());
            return !report.HasParseError() && !report["initialized"].GetBool() && report["endpoints"].Empty();
        }),
    };
    bool responsive = true;
    for (auto& query : queries) {
        if (query.wait_for(300ms) != std::future_status::ready) responsive = false;
    }
    // 无论断言是否失败，先解除所有阻塞并回收线程，不留下悬空引用。
    gate.open();
    operation.get();
    bool unavailable = true;
    for (auto& query : queries) unavailable = query.get() && unavailable;
    helper.Shutdown();
    require(responsive, "UI generation/diagnostic query waited for a blocked COM lifecycle operation");
    require(unavailable, "detached or unpublished runtime still exposed an endpoint");
}

void blockedOperation(const std::string& name) {
    GameInputHelper helper;
    if (name == "blocked_release") require(helper.Initialize(), "setup initialization failed");
    Gate& gate = name == "blocked_create" ? createGate : name == "blocked_register" ? registerGate : releaseGate;
    gate.enabled = true;
    auto operation = std::async(std::launch::async, [&] {
        if (name == "blocked_release") helper.ShutdownConnection();
        else require(helper.Initialize(), "fake initialization failed");
    });
    gate.wait();
    responsiveQueries(helper, gate, operation);
}

void shutdownCallback() {
    GameInputHelper helper;
    require(helper.Initialize(), "setup initialization failed");
    runtime.emit();
    require(helper.GetRumbleGeneration(kTarget) != 0, "setup device was not published");
    const auto generation = helper.GetRuntimeGeneration();
    runtime.emitDuringUnregister = true;
    unregisterGate.enabled = true;
    auto operation = std::async(std::launch::async, [&] { helper.ShutdownConnection(); });
    unregisterGate.wait();
    rapidjson::Document report;
    report.Parse(helper.GetDiagnosticsJSON(kTarget).c_str());
    const bool hidden = !report.HasParseError() && report["endpoints"].Empty();
    const bool invalidated = helper.GetRuntimeGeneration() != generation;
    unregisterGate.open();
    operation.get();
    helper.Shutdown();
    require(hidden, "old callback republished a device during shutdown");
    require(invalidated, "detach did not invalidate the old runtime generation");
}

void loggingTail() {
    GameInputHelper helper;
    createResult = E_FAIL;
    logGate.enabled = true;
    helper.EnsureDeviceAvailable(kTarget);
    logGate.wait();
    expireThrottle(helper);
    auto schedule = std::async(std::launch::async, [&] { helper.EnsureDeviceAvailable(kTarget); });
    const bool responsive = schedule.wait_for(300ms) == std::future_status::ready;
    logGate.open();
    schedule.get();
    helper.Shutdown();
    require(responsive, "UI joined a recovery worker still finishing its final log");
}

void healthyRetry() {
    GameInputHelper helper;
    createResult = E_FAIL;
    helper.EnsureDeviceAvailable(kTarget);
    finishRecovery(helper);
    require(creates == 1 && helper.m_consecutiveRecoveryFailures == 1, "failed first attempt was not recorded");
    createResult = S_OK;
    runtime.publishOnProbe = true;
    expireThrottle(helper);
    helper.EnsureDeviceAvailable(kTarget);
    finishRecovery(helper);
    const bool recovered = creates == 2 && helper.GetRumbleGeneration(kTarget) != 0 &&
        helper.m_recoverySuccessCount == 1 && helper.m_consecutiveRecoveryFailures == 0;
    helper.Shutdown();
    require(recovered, "healthy retry no longer rebuilds and publishes the target endpoint");
}

void serviceGate() {
    GameInputHelper helper;
    require(helper.Initialize(), "setup initialization failed");
    const auto generation = helper.GetRuntimeGeneration();
    serviceHealth.state = SERVICE_STOP_PENDING;
    serviceHealth.recoveryAllowed = false;
    runtime.publishOnProbe = true;
    const auto before = GetTickCount64();
    helper.EnsureDeviceAvailable(kTarget);
    finishRecovery(helper);
    const bool untouched = creates == 1 && releases == 0 && helper.GetRuntimeGeneration() == generation;
    const bool deferred = helper.m_recoveryAttemptCount == 0 && !helper.m_recoveryInProgress &&
        helper.m_recoveryCooldownUntilMs >= before + 15000;
    const auto checks = healthQueries.load();
    helper.EnsureDeviceAvailable(kTarget);
    finishRecovery(helper);
    const bool cooldown = healthQueries == checks;
    expireThrottle(helper);
    helper.EnsureDeviceAvailable(kTarget);
    finishRecovery(helper);
    const bool quiet = blockedLogs == 1 && healthQueries == checks + 1;
    serviceHealth.state = SERVICE_RUNNING;
    serviceHealth.recoveryAllowed = true;
    expireThrottle(helper);
    helper.EnsureDeviceAvailable(kTarget);
    finishRecovery(helper);
    const bool rebuilt = helper.m_recoveryAttemptCount == 1 && creates == 2 && releases >= 1 &&
        helper.GetRumbleGeneration(kTarget) != 0;
    helper.Shutdown();
    require(untouched, "pending service caused runtime create/release or generation change");
    require(deferred, "pending service consumed an attempt or failed to set 15-second cooldown");
    require(cooldown, "service health was polled before cooldown elapsed");
    require(quiet, "unchanged pending service produced duplicate warnings or skipped recheck");
    require(rebuilt, "running service did not resume healthy runtime rebuild");
}

void unsupportedRuntime() {
    const HRESULT cases[] = {
        E_NOINTERFACE,
        HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND),
        HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND),
        REGDB_E_CLASSNOTREG,
    };
    for (const HRESULT hr : cases) {
        creates = 0;
        healthQueries = 0;
        createResult = hr;
        GameInputHelper helper;
        require(!helper.Initialize() && helper.IsRuntimeUnsupported(), "unavailable runtime was not classified");
        helper.EnsureDeviceAvailable(kTarget);
        finishRecovery(helper);
        const bool skipped = creates == 1 && helper.m_recoveryAttemptCount == 0 && healthQueries == 0;
        helper.Shutdown();
        require(skipped, "unsupported runtime kept rebuilding GameInput");
    }
}

struct ReadingContext {
    Gate callback;
    std::atomic<bool> alive{true};
    std::atomic<bool> touchedAfterStop{false};
    static void CALLBACK consume(GameInputCallbackToken, void* ctx, IGameInputReading*) {
        auto& self = *static_cast<ReadingContext*>(ctx);
        if (!self.alive.load()) self.touchedAfterStop = true;
        self.callback.hit();
        if (!self.alive.load()) self.touchedAfterStop = true;
    }
};

bool registerReading(GameInputHelper& helper, ReadingContext& context,
    GameInputCallbackToken& token, uint64_t generation, bool& temporary) {
    temporary = false;
    return helper.RegisterReadingCallback(kTarget, GameInputKindGamepad,
        ReadingContext::consume, &context, &token, generation/* TEMPORARY_ARGUMENT */);
}

GameInputCallbackToken setupReading(GameInputHelper& helper, ReadingContext& context) {
    require(helper.Initialize(), "setup initialization failed");
    runtime.emit();
    GameInputCallbackToken token = 0;
    bool temporary = false;
    require(registerReading(helper, context, token, helper.GetRuntimeGeneration(), temporary),
        "setup reading registration failed");
    require(token != 0 && !temporary, "successful registration did not produce a permanent token");
    return token;
}

void readingDrain(bool testRegistration) {
    GameInputHelper helper;
    ReadingContext context;
    const auto token = setupReading(helper, context);
    const auto generation = helper.GetRuntimeGeneration();
    // 第二个 token 没有活动回调，也必须被 teardown 一并注销。
    ReadingContext otherContext;
    GameInputCallbackToken otherToken = 0;
    bool temporary = false;
    require(registerReading(helper, otherContext, otherToken, generation, temporary),
        "second reading registration failed");
    context.callback.enabled = true;
    auto callback = std::async(std::launch::async, [&] { runtime.emitReading(token); });
    context.callback.wait();
    auto teardown = std::async(std::launch::async, [&] { helper.ShutdownConnection(); });
    if (!readingDrainEntered.waitFor(1s)) {
        // 旧基线根本不注销 reading token；先结束活动回调，再输出明确失败。
        context.callback.open();
        callback.get();
        teardown.get();
        helper.Shutdown();
        require(false, "shutdown never began draining registered reading tokens");
    }
    std::promise<void> callerStarted;
    GameInputCallbackToken newToken = 123;
    bool registered = false;
    bool temporarilyUnavailable = false;
    const auto calls = readingRegisters.load();
    auto caller = std::async(std::launch::async, [&] {
        callerStarted.set_value();
        if (testRegistration) {
            registered = registerReading(helper, otherContext, newToken, generation, temporarilyUnavailable);
        } else {
            helper.UnregisterReadingCallback(token, generation);
            context.alive = false;
        }
    });
    callerStarted.get_future().wait();
    const bool returned = caller.wait_for(300ms) == std::future_status::ready;
    const bool teardownWaiting = teardown.wait_for(0ms) != std::future_status::ready;
    const bool contextAlive = context.alive.load();
    context.callback.open();
    callback.get();
    teardown.get();
    caller.get();
    helper.Shutdown();
    require(teardownWaiting, "shutdown returned while an old reading callback was active");
    require(readingUnregisters == 2, "shutdown did not drain every registered reading token");
    if (testRegistration) {
        require(returned, "new registration waited for callback drain instead of returning unavailable");
        require(!registered && temporarilyUnavailable && newToken == 0 && readingRegisters == calls,
            "draining accepted a new runtime registration or did not report temporary unavailability");
    } else {
        require(!returned && contextAlive && !context.touchedAfterStop,
            "old-context unregister returned before its active callback completed");
    }
}

void readingStopAfterDrain() {
    GameInputHelper helper;
    ReadingContext context;
    const auto token = setupReading(helper, context);
    const auto generation = helper.GetRuntimeGeneration();
    releaseGate.enabled = true;
    auto teardown = std::async(std::launch::async, [&] { helper.ShutdownConnection(); });
    releaseGate.wait();
    const bool drained = readingUnregisters == 1;
    auto stop = std::async(std::launch::async, [&] { helper.UnregisterReadingCallback(token, generation); });
    const bool returned = stop.wait_for(300ms) == std::future_status::ready;
    releaseGate.open();
    teardown.get();
    stop.get();
    helper.Shutdown();
    require(drained, "runtime reached final Release before reading token was drained");
    require(returned, "old token stop waited for runtime Release after callback drain completed");
    require(readingUnregisters == 1, "old token stop tried to unregister an already-drained token again");
}

void readingRegisterRace() {
    GameInputHelper helper;
    ReadingContext context;
    require(helper.Initialize(), "setup initialization failed");
    runtime.emit();
    const auto generation = helper.GetRuntimeGeneration();
    readingRegisterGate.enabled = true;
    GameInputCallbackToken token = 0;
    bool temporary = false;
    auto registration = std::async(std::launch::async, [&] {
        return registerReading(helper, context, token, generation, temporary);
    });
    readingRegisterGate.wait();
    std::promise<void> teardownStarted;
    auto teardown = std::async(std::launch::async, [&] {
        teardownStarted.set_value();
        helper.ShutdownConnection();
    });
    teardownStarted.get_future().wait();
    const bool waiting = teardown.wait_for(300ms) != std::future_status::ready;
    const bool attached = helper.GetRuntimeGeneration() == generation;
    readingRegisterGate.open();
    const bool registered = registration.get();
    teardown.get();
    helper.UnregisterReadingCallback(token, generation);
    helper.Shutdown();
    require(waiting && attached, "shutdown retired runtime while reading registration was in flight");
    require(registered && token != 0 && readingUnregisters == 1,
        "in-flight registration escaped shutdown token tracking/drain");
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "one test case required");
        const std::string name = argv[1];
        if (name.rfind("blocked_", 0) == 0) blockedOperation(name);
        else if (name == "shutdown_callback") shutdownCallback();
        else if (name == "logging_tail") loggingTail();
        else if (name == "healthy_retry") healthyRetry();
        else if (name == "unsupported_runtime") unsupportedRuntime();
        else if (name == "service_gate") serviceGate();
        else if (name == "reading_drain") readingDrain(false);
        else if (name == "reading_stop_after_drain") readingStopAfterDrain();
        else if (name == "reading_register_during_drain") readingDrain(true);
        else if (name == "reading_register_race") readingRegisterRace();
        else throw std::runtime_error("unknown test case");
        std::cout << "PASS " << name << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << argv[1] << ": " << error.what() << '\n';
        return 1;
    }
}
'''


def sources(baseline):
    def read(path):
        if baseline:
            return subprocess.check_output(
                ["git", "show", f"HEAD:{path}"], cwd=ROOT, encoding="utf-8",
            )
        return (ROOT / path).read_text(encoding="utf-8-sig")

    source = read("src/GameInputHelper.cpp")
    header = read("include/GameInputHelper.h")
    signatures = (
        "bool IsRuntimeUnavailableHresult(",
        "std::string GuidToCompactString(",
        "bool GameInputHelper::Initialize(", "void GameInputHelper::Shutdown()",
        "void GameInputHelper::ShutdownConnection(",
        "void GameInputHelper::EnsureDeviceAvailable(",
        "void GameInputHelper::RunRecovery(",
        "uint64_t GameInputHelper::GetRuntimeGeneration(",
        "bool GameInputHelper::IsRuntimeUnsupported(",
        "uint64_t GameInputHelper::GetRumbleGeneration(",
        "GameInputHelper::DeviceEntry* GameInputHelper::FindRumbleDeviceLocked(",
        "bool GameInputHelper::HasContainerEndpointLocked(",
        "void GameInputHelper::StopAllLocked(",
        "std::string GameInputHelper::GetDiagnosticsJSON(",
        "void CALLBACK GameInputHelper::OnDeviceStatusChanged(",
        "bool GameInputHelper::RegisterReadingCallback(",
        "void GameInputHelper::UnregisterReadingCallback(",
    )
    constants = "\n".join(re.findall(r"^constexpr uint\d+_t k\w+Recovery\w*.*?;|^constexpr uint\d+_t kRecovery\w+.*?;", source, re.MULTILINE))
    bodies = constants + "\n" + "\n".join(extract(source, name) for name in signatures)
    # 仅公开临时头文件的测试访问权限；不替换任何被测函数体。
    header = header.replace('"../packages/Microsoft.GameInput.3.2.138/native/include/GameInput.h"', '"GameInputSdk.h"')
    header = header.replace("private:", "public:")
    sdk = SDK.read_text(encoding="utf-8-sig")
    harness = HARNESS.replace("// DEVICE_DEFAULTS", defaults(sdk, "IGameInputDevice"))
    harness = harness.replace("// RUNTIME_DEFAULTS", defaults(sdk, "IGameInput"))
    harness = harness.replace("// PRODUCTION_FUNCTIONS", bodies + "\nGameInputHelper::~GameInputHelper() { Shutdown(); }\n")
    temporary_argument = ", &temporary" if "bool* temporarilyUnavailable" in source else ""
    harness = harness.replace("/* TEMPORARY_ARGUMENT */", temporary_argument)
    finish = "if (helper.m_recoveryTask.valid()) helper.m_recoveryTask.get();" if "m_recoveryTask" in header else "if (helper.m_recoveryThread.joinable()) helper.m_recoveryThread.join();"
    return header, harness.replace("// FINISH_RECOVERY", finish)


def compiler_environment():
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = Path(subprocess.check_output([
        str(vswhere), "-latest", "-products", "*", "-requires",
        "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath",
    ], text=True).strip())
    setup = installation / "Common7/Tools/VsDevCmd.bat"
    output = subprocess.check_output(
        f'cmd.exe /d /s /c ""{setup}" -no_logo -arch=x64 >nul && set"',
        text=True, errors="replace",
    )
    environment = dict(os.environ)
    for line in output.splitlines():
        key, separator, value = line.partition("=")
        if separator and key:
            environment[key] = value
    compiler = sorted((installation / "VC/Tools/MSVC").glob("*/bin/Hostx64/x64/cl.exe"))[-1]
    return compiler, environment


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", action="store_true", help="Compile HEAD lifecycle source/header; expect regression failures")
    parser.add_argument("--case", choices=CASES, action="append", help="Run only the named case (repeatable)")
    args = parser.parse_args()
    header, harness = sources(args.baseline)
    compiler, environment = compiler_environment()
    failures = 0
    with tempfile.TemporaryDirectory(prefix="cm-gameinput-lifecycle-") as directory:
        work = Path(directory)
        (work / "LifecycleHelper.h").write_text(header, encoding="utf-8")
        (work / "GameInputSdk.h").write_text(SDK.read_text(encoding="utf-8-sig"), encoding="utf-8")
        (work / "lifecycle_tests.cpp").write_text(harness, encoding="utf-8")
        subprocess.run([
            str(compiler), "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/W3",
            "/I" + str(ROOT / "include"), "lifecycle_tests.cpp", "/Felifecycle_tests.exe",
            "/link", "ole32.lib",
        ], cwd=work, env=environment, check=True, timeout=60)
        # 每例独立进程；真正的死锁被父进程终止，不让线程析构无限等待。
        for case in args.case or CASES:
            try:
                result = subprocess.run([str(work / "lifecycle_tests.exe"), case], timeout=12)
                failures += result.returncode != 0
            except subprocess.TimeoutExpired:
                print(f"FAIL {case}: child exceeded 12-second deadlock watchdog", flush=True)
                failures += 1
    print(f"{'HEAD baseline' if args.baseline else 'Working tree'}: {failures} failing case(s)")
    return int(failures != 0)


if __name__ == "__main__":
    raise SystemExit(main())
