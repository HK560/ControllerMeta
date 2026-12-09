"""使用模拟驱动执行真实 C++ 输出函数；不连接设备，不依赖前端或测试库。"""

from pathlib import Path
import os
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]


def function(file, signature):
    source = (ROOT / file).read_text(encoding="utf-8")
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2] + "\n"


HARNESS = r"""
#include <algorithm>
#include <bit>
#include <cstdint>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

using GUID = unsigned;
constexpr GUID GUID_NULL = 0;
using GameInputRumbleMotors = unsigned;
constexpr unsigned GameInputRumbleNone = 0, GameInputKindGamepad = 1;
constexpr unsigned GameInputRumbleLeftTrigger = 4, GameInputRumbleRightTrigger = 8;
struct GameInputRumbleParams {
    float lowFrequency{}, highFrequency{}, leftTrigger{}, rightTrigger{};
};
struct Driver {
    std::vector<GameInputRumbleParams> writes;
    void SetRumbleState(const GameInputRumbleParams* p) { writes.push_back(*p); }
};
struct GameInputHelper {
    struct DeviceEntry {
        Driver* device{};
        GUID containerId{};
        unsigned supportedRumbleMotors{}, supportedInput = GameInputKindGamepad;
        uint64_t generation{};
        bool rumbleSubmitted{};
        uint64_t rumbleSubmissionCount{};
        GameInputRumbleParams lastRumbleParams{};
    };
    std::mutex m_mutex;
    std::vector<DeviceEntry> m_devices;
    uint64_t next = 0;
    DeviceEntry* FindRumbleDeviceLocked(const GUID&);
    uint64_t GetRumbleGeneration(const GUID&);
    bool GetRumbleCapabilities(const GUID&, unsigned&);
    bool SetRumble(const GUID&, float, float, float = 0, float = 0, uint64_t = 0);
    uint64_t Add(Driver& driver, GUID id, unsigned caps = 15) {
        m_devices.push_back({&driver, id, caps, GameInputKindGamepad, ++next});
        return next;
    }
} g_gameInputHelper;
enum class GamepadProtocol { HID, XInput, GameInput, SteamInput };
enum class DataSource { Auto, XInput, GameInput, SteamInput };
struct IGamepad {
    GUID containerId = 1;
    GamepadProtocol protocol = GamepadProtocol::HID;
    uint64_t steamHandle = 0;
    int xinputIndex = -1;
    uint16_t vendor = 0x045e;
    bool protocolHandler = false;
    std::vector<GameInputRumbleParams> direct;
    GUID GetContainerId() const { return containerId; }
    GamepadProtocol GetProtocol() const { return protocol; }
    uint16_t GetVendorId() const { return vendor; }
    uint16_t GetProductId() const { return 0x02ff; }
    int GetResolvedXInputIndex() const { return xinputIndex; }
    bool HasProtocolHandler() const { return protocolHandler; }
    void SetVibration(float l, float r) {
        direct.push_back({l, r, 0, 0});
        if (protocol == GamepadProtocol::GameInput)
            g_gameInputHelper.SetRumble(containerId, l, r, l, r);
    }
};
struct GamepadManager {
    bool unified = true, assists = true;
    std::shared_ptr<IGamepad> active;
    std::vector<std::shared_ptr<IGamepad>> devices;
    bool AreCrossProtocolAssistsEnabled() const { return assists; }
    bool IsUnifiedDeviceRecognitionEnabled() const { return unified; }
    auto GetActiveDevice() { return active; }
    bool IsDevicePresent(const IGamepad* device) const {
        for (const auto& p : devices) if (p.get() == device) return true;
        return false;
    }
};
struct SteamInfo {
    uint64_t handle = 0;
    bool IsValid() const { return handle != 0; }
};
struct SteamMock {
    bool IsAvailable() const { return true; }
    SteamInfo FindByHandle(uint64_t handle) { return {handle}; }
    void SetVibration(uint64_t, float, float, float, float) {}
};
SteamMock& SteamService() { static SteamMock service; return service; }
SteamInfo ResolveSteamInputHandle(const IGamepad& pad) { return {pad.steamHandle}; }
DataSource ResolveEffectiveDataSource(const IGamepad& pad, bool) {
    return pad.protocol == GamepadProtocol::SteamInput ? DataSource::SteamInput : DataSource::Auto;
}
unsigned logCount = 0, diagnosticCollections = 0;
std::vector<std::string> loggedMessages;
void LogToFrontend(const std::string& message, const char*) { ++logCount; loggedMessages.push_back(message); }
struct AppHost {
    static AppHost& Get() { static AppHost host; return host; }
    bool IsWindowActive() const { return true; }
};
uint64_t testNow = 100;
uint64_t GetTickCount64() { return testNow; }
constexpr uint64_t kRumbleKeepAliveIntervalMs = 16;
constexpr uint64_t kRumbleDiagnosticsIntervalMs = 5000;
struct Provider { void StopPolling() {} };
struct DataPipeline {
    GamepadManager* m_gamepadManager{};
    bool m_triggerLinkage = false, m_rumbleGripEnabled = true, m_rumbleTriggerEnabled = true;
    float m_lastVibLeft{}, m_lastVibRight{}, m_lastVibTriggerL{}, m_lastVibTriggerR{};
    uint64_t m_lastVibTime{}, m_rumbleGameInputGeneration{}, m_rumbleSteamHandle{}, m_rumbleSession{};
    uint64_t m_lastRumbleTargetCheck{};
    GUID m_rumbleContainerId{};
    int m_rumbleXInputIndex = -1;
    bool m_rumbleWarningLogged = false, m_steamInputDataMode = false;
    bool m_rumbleTargetConnected = false;
    bool m_rumbleUsedDirect = false;
    struct RumbleFailure {
        uint64_t timestampMs{}, session{}, expectedGeneration{};
        GUID containerId{};
        uint16_t vendorId{}, productId{};
        int xinputIndex = -1;
        bool windowActive{}, unified{}, assists{}, gameInputOutputAllowed{};
        DataSource source = DataSource::Auto;
        float left{}, right{}, triggerL{}, triggerR{};
    } m_lastRumbleFailure;
    bool m_rumbleDiagnosticsPending = false;
    uint64_t m_lastRumbleDiagnosticsMs{}, m_rumbleFailureCount{};
    unsigned m_rumbleDiagnosticFollowups = 0;
    uint64_t m_rejectedRumbleSessionCount{}, m_lastRejectedRumbleLogMs{};
    std::weak_ptr<IGamepad> m_rumbleDevice;
    std::unique_ptr<Provider> m_xinputProvider, m_gameInputProvider;
    void PublishRumbleSession() {}
    void ResetRumbleOutput();
    void SyncRumbleTarget(const std::shared_ptr<IGamepad>&);
    bool IsRumbleSessionCurrent(const std::string&);
    void InternalSetVibration(IGamepad*, float, float, float, float);
    void SetRumbleChannels(bool, bool);
    void StopAllVibration();
    void UpdateTriggerLinkageState(float, float);
    void UpdateManualRumble(float, float, float, float);
    void TickManualRumbleKeepAlive(const std::shared_ptr<IGamepad>&, uint64_t);
    void RecordRumbleFailure(IGamepad*, float, float, float, float);
    void FlushRumbleDiagnostics();
    std::string GetRumbleDiagnosticsJSON() { ++diagnosticCollections; return "{}"; }
};
// 生产函数插入点

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
void expect(const Driver& driver, float l, float r, float lt, float rt) {
    check(!driver.writes.empty(), "expected a driver write");
    const auto& p = driver.writes.back();
    check(p.lowFrequency == l && p.highFrequency == r &&
          p.leftTrigger == lt && p.rightTrigger == rt, "incorrect four-channel packet");
}
struct Fixture {
    GamepadManager manager;
    DataPipeline pipeline;
    Driver a, b;
    std::shared_ptr<IGamepad> pad = std::make_shared<IGamepad>();
    Fixture(bool native = false, bool unified = true) {
        g_gameInputHelper.m_devices.clear();
        testNow = 100;
        manager.unified = unified;
        manager.assists = unified;
        if (native) pad->protocol = GamepadProtocol::GameInput;
        manager.active = pad;
        manager.devices = {pad};
        g_gameInputHelper.Add(a, 1);
        pipeline.m_gamepadManager = &manager;
        pipeline.SyncRumbleTarget(pad);
    }
};
int main() {
    int passed = 0, failed = 0;
    auto test = [&](const char* name, auto run) {
        try { run(); ++passed; std::cout << "PASS " << name << '\n'; }
        catch (const std::exception& e) { ++failed; std::cerr << "FAIL " << name << ": " << e.what() << '\n'; }
    };
    test("native split mode preserves independent triggers", [] {
        Fixture f(true, false);
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        expect(f.a, 0, 0, .8f, .4f);
        check(f.pad->direct.empty(), "native GameInput used two-channel fallback");
        const auto& endpoint = g_gameInputHelper.m_devices[0];
        check(endpoint.rumbleSubmissionCount == 1 && endpoint.lastRumbleParams.leftTrigger == .8f &&
              endpoint.lastRumbleParams.rightTrigger == .4f, "submission evidence was not retained");
    });
    test("native split mode respects both channel mutes", [] {
        Fixture f(true, false);
        f.pipeline.UpdateManualRumble(.8f, .4f, .6f, .2f);
        f.pipeline.SetRumbleChannels(true, false);
        expect(f.a, .8f, .4f, 0, 0);
        f.pipeline.SetRumbleChannels(false, true);
        expect(f.a, 0, 0, .6f, .2f);
    });
    test("ambiguous XInput pairing keeps exact GameInput output", [] {
        Fixture f;
        f.manager.assists = false;
        f.pipeline.UpdateManualRumble(.1f, .2f, .3f, .4f);
        expect(f.a, .1f, .2f, .3f, .4f);
        check(f.pad->direct.empty(), "unnecessary XInput writer could overwrite triggers");
    });
    test("explicit HID split mode never crosses protocols", [] {
        Fixture f(false, false);
        f.pipeline.UpdateManualRumble(.1f, .2f, .3f, .4f);
        check(f.a.writes.empty(), "explicit protocol separation was bypassed");
        check(f.pad->direct.size() == 1, "grip fallback missing");
    });
    test("trigger-only selection on two-motor XInput sends no trigger emulation", [] {
        Fixture f;
        f.pad->protocol = GamepadProtocol::XInput;
        g_gameInputHelper.m_devices[0].supportedRumbleMotors = 3;
        f.pipeline.SetRumbleChannels(false, true);
        f.pipeline.UpdateTriggerLinkageState(.8f, .4f);
        expect(f.a, 0, 0, 0, 0);
        check(f.pad->direct.empty(), "unexpected XInput fallback");
        f.pipeline.SetRumbleChannels(true, true);
        expect(f.a, .8f, .4f, 0, 0);
        f.pipeline.SetRumbleChannels(false, true);
        expect(f.a, 0, 0, 0, 0);
    });
    test("missing capabilities never submit trigger emulation", [] {
        Fixture f;
        g_gameInputHelper.m_devices[0].supportedRumbleMotors = 0;
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        check(f.a.writes.empty(), "unsupported trigger probe submitted");
        check(f.pad->direct.size() == 1 && f.pad->direct.back().lowFrequency == 0 &&
              f.pad->direct.back().highFrequency == 0, "trigger request leaked into grip fallback");
    });
    test("each trigger capability is filtered independently for all callers", [] {
        for (unsigned caps : {7u, 11u, 15u}) {
            Fixture f;
            g_gameInputHelper.m_devices[0].supportedRumbleMotors = caps;
            check(g_gameInputHelper.SetRumble(1, .2f, .3f, .8f, .4f), "output rejected");
            expect(f.a, .2f, .3f, (caps & 4) ? .8f : 0, (caps & 8) ? .4f : 0);
            check(g_gameInputHelper.SetRumble(1, 0, 0, 0, 0), "stop rejected");
            expect(f.a, 0, 0, 0, 0);
        }
    });
    test("unknown grip-only capability preserves protocol fallback", [] {
        Fixture f;
        g_gameInputHelper.m_devices[0].supportedRumbleMotors = 0;
        f.pipeline.UpdateManualRumble(.8f, .4f, 0, 0);
        check(f.a.writes.empty() && f.pad->direct.size() == 1, "grip fallback suppressed");
    });
    test("same model on another container receives no command", [] {
        Fixture f;
        g_gameInputHelper.Add(f.b, 2);
        f.pipeline.UpdateManualRumble(.1f, .2f, .3f, .4f);
        expect(f.a, .1f, .2f, .3f, .4f);
        check(f.b.writes.empty(), "output broadcast to another controller");
    });
    test("capability queries use only a unique exact endpoint and never probe motors", [] {
        Fixture f;
        g_gameInputHelper.m_devices[0].supportedRumbleMotors = 7;
        unsigned motors = 99;
        check(g_gameInputHelper.GetRumbleCapabilities(1, motors) && motors == 7, "endpoint capabilities lost");
        check(f.a.writes.empty(), "capability query sent rumble");
        g_gameInputHelper.Add(f.b, 1, 7);
        check(!g_gameInputHelper.GetRumbleCapabilities(1, motors) && motors == 0, "ambiguous capabilities advertised");
        check(!g_gameInputHelper.GetRumbleCapabilities(0, motors), "empty container advertised capabilities");
        check(f.a.writes.empty() && f.b.writes.empty(), "capability query probed hardware");
    });
    test("empty container never broadcasts", [] {
        Fixture f;
        check(!g_gameInputHelper.SetRumble(0, 1, 1, 1, 1), "null container accepted");
        check(f.a.writes.empty(), "null container wrote output");
    });
    test("equally capable endpoints are refused without guessing", [] {
        Fixture f;
        g_gameInputHelper.Add(f.b, 1);
        check(g_gameInputHelper.GetRumbleGeneration(1) == 0, "ambiguous endpoint accepted");
        check(!g_gameInputHelper.SetRumble(1, 1, 1, 1, 1), "ambiguous output sent");
        check(f.a.writes.empty() && f.b.writes.empty(), "ambiguous output broadcast");
    });
    test("single more capable endpoint wins within the exact container", [] {
        Fixture f;
        g_gameInputHelper.m_devices[0].supportedRumbleMotors = 3;
        g_gameInputHelper.Add(f.b, 1);
        check(g_gameInputHelper.SetRumble(1, .1f, .2f, .3f, .4f), "output not submitted");
        expect(f.b, .1f, .2f, .3f, .4f);
        check(f.a.writes.empty(), "multiple output writers used");
    });
    test("old generation cannot send to a reconnected endpoint", [] {
        Fixture f;
        auto old = g_gameInputHelper.GetRumbleGeneration(1);
        g_gameInputHelper.m_devices.clear();
        g_gameInputHelper.Add(f.b, 1);
        check(!g_gameInputHelper.SetRumble(1, 1, 1, 1, 1, old), "old generation accepted");
        check(f.b.writes.empty(), "old command reached reconnected device");
    });
    test("disconnect between checks cannot fall through to a reused XInput slot", [] {
        Fixture f;
        f.pad->xinputIndex = 0;
        f.pipeline.SyncRumbleTarget(f.pad);
        g_gameInputHelper.m_devices.clear();
        g_gameInputHelper.Add(f.b, 2);
        f.pipeline.InternalSetVibration(f.pad.get(), 1, 1, 1, 1);
        check(f.pad->direct.empty(), "lost GameInput endpoint fell through to XInput");
        check(f.b.writes.empty(), "new physical controller received stale output");
    });
    test("automatic fallback clears cache and stops only old controller", [] {
        Fixture f;
        auto other = std::make_shared<IGamepad>();
        other->containerId = 2;
        f.manager.devices.push_back(other);
        g_gameInputHelper.Add(f.b, 2);
        f.pipeline.UpdateManualRumble(.1f, .2f, .3f, .4f);
        auto oldSession = std::to_string(f.pipeline.m_rumbleSession);
        f.manager.active = other;
        f.pipeline.TickManualRumbleKeepAlive(other, testNow + 16);
        expect(f.a, 0, 0, 0, 0);
        check(f.b.writes.empty(), "new active controller inherited rumble");
        check(!f.pipeline.IsRumbleSessionCurrent(oldSession), "old IPC session accepted");
        check(f.pipeline.m_lastVibTriggerL == 0, "old amplitudes retained");
    });
    test("same logical device reconnect invalidates the output session", [] {
        Fixture f(true);
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        auto oldSession = std::to_string(f.pipeline.m_rumbleSession);
        g_gameInputHelper.m_devices.clear();
        g_gameInputHelper.Add(f.b, 1);
        f.pipeline.TickManualRumbleKeepAlive(f.pad, testNow + 16);
        check(f.b.writes.empty(), "reconnect resumed or stopped a new endpoint");
        check(!f.pipeline.IsRumbleSessionCurrent(oldSession), "reconnected session reused old token");
    });
    test("change after IPC validation drops the pending packet", [] {
        Fixture f;
        auto oldSession = std::to_string(f.pipeline.m_rumbleSession);
        check(f.pipeline.IsRumbleSessionCurrent(oldSession), "initial session invalid");
        auto other = std::make_shared<IGamepad>();
        other->containerId = 2;
        f.manager.active = other;
        f.manager.devices.push_back(other);
        g_gameInputHelper.Add(f.b, 2);
        f.pipeline.UpdateManualRumble(1, 1, 1, 1);
        check(f.b.writes.empty(), "packet was rebound after IPC validation");
    });
    test("immediate basic stop considers previous trigger-only amplitudes", [] {
        Fixture f;
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        f.pipeline.UpdateTriggerLinkageState(0, 0);
        check(f.a.writes.size() == 2, "stop was throttled as unchanged");
        expect(f.a, 0, 0, 0, 0);
    });
    test("keep-alive is bounded and stops after explicit zero", [] {
        Fixture f;
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        f.pipeline.TickManualRumbleKeepAlive(f.pad, testNow + 15);
        check(f.a.writes.size() == 1, "keep-alive emitted too early");
        f.pipeline.TickManualRumbleKeepAlive(f.pad, testNow + 16);
        check(f.a.writes.size() == 2, "keep-alive missing");
        testNow += 17;
        f.pipeline.UpdateManualRumble(0, 0, 0, 0);
        auto count = f.a.writes.size();
        f.pipeline.TickManualRumbleKeepAlive(f.pad, testNow + 1000);
        check(f.a.writes.size() == count, "zero state kept sending");
    });
    test("selection stop leaves another controller untouched", [] {
        Fixture f;
        g_gameInputHelper.Add(f.b, 2);
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        f.pipeline.StopAllVibration();
        expect(f.a, 0, 0, 0, 0);
        check(f.b.writes.empty(), "selection used global StopAll");
    });
    test("disconnection clears linkage and rejects output with no target", [] {
        Fixture f;
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        f.pipeline.m_triggerLinkage = true;
        f.manager.active.reset();
        f.manager.devices.clear();
        g_gameInputHelper.m_devices.clear();
        f.pipeline.TickManualRumbleKeepAlive(nullptr, testNow + 16);
        check(!f.pipeline.m_triggerLinkage && f.pipeline.m_lastVibTriggerL == 0, "disconnected state retained");
        f.pipeline.UpdateManualRumble(1, 1, 1, 1);
        check(f.pipeline.m_lastVibLeft == 0, "command cached with no device");
    });
    test("expired target with no container still invalidates its session", [] {
        Fixture f(false, false);
        f.pad->containerId = 0;
        f.pipeline.SyncRumbleTarget(f.pad);
        f.pipeline.UpdateManualRumble(.8f, .4f, 0, 0);
        auto oldSession = f.pipeline.m_rumbleSession;
        f.manager.active.reset();
        f.manager.devices.clear();
        f.pad.reset();
        f.pipeline.TickManualRumbleKeepAlive(nullptr, testNow + 16);
        check(f.pipeline.m_rumbleSession != oldSession, "expired weak target was confused with no target");
        check(f.pipeline.m_lastVibLeft == 0, "expired target retained output");
    });
    test("missing physical endpoint records independent trigger request without collecting environment", [] {
        Fixture f;
        g_gameInputHelper.m_devices.clear();
        f.pipeline.SyncRumbleTarget(f.pad);
        auto collections = diagnosticCollections;
        f.pipeline.UpdateManualRumble(.1f, .2f, .8f, .4f);
        const auto& failure = f.pipeline.m_lastRumbleFailure;
        check(failure.containerId == 1 && failure.triggerL == .8f && failure.triggerR == .4f,
              "missing target identity or trigger values");
        check(failure.session == f.pipeline.m_rumbleSession && failure.expectedGeneration == 0,
              "missing failure session identity");
        check(f.pipeline.m_rumbleDiagnosticsPending && diagnosticCollections == collections,
              "environment query entered the output path");
        f.pipeline.TickManualRumbleKeepAlive(f.pad, testNow + 16);
        check(f.pipeline.m_rumbleFailureCount == 1, "keepalive duplicated failure event");
    });
    test("split HID failure explains disabled GameInput without enabling cross-protocol output", [] {
        Fixture f(false, false);
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        check(!f.pipeline.m_lastRumbleFailure.gameInputOutputAllowed,
              "split HID failure incorrectly permits GameInput");
        f.manager.unified = true;
        const auto messages = loggedMessages.size();
        f.pipeline.FlushRumbleDiagnostics();
        check(loggedMessages.size() == messages + 2 &&
            loggedMessages[messages].find("protocol_split") != std::string::npos,
            "failure-time routing policy was lost or not explained");
        check(f.a.writes.empty(), "diagnostics enabled cross-protocol output");
        const auto count = loggedMessages.size();
        f.pipeline.FlushRumbleDiagnostics();
        check(loggedMessages.size() == count, "routing explanation flooded logs");
    });
    test("native split GameInput failure remains eligible for runtime recovery", [] {
        Fixture f(false, false);
        f.pad->protocol = GamepadProtocol::GameInput;
        g_gameInputHelper.m_devices.clear();
        f.pipeline.SyncRumbleTarget(f.pad);
        f.pipeline.UpdateManualRumble(0, 0, .8f, .4f);
        check(f.pipeline.m_lastRumbleFailure.gameInputOutputAllowed,
              "native GameInput failure was misclassified as protocol split");
        const auto messages = loggedMessages.size();
        f.pipeline.FlushRumbleDiagnostics();
        check(loggedMessages.size() == messages + 1,
              "eligible native route received disabled-policy warning");
    });
    test("deferred diagnostics are bounded across rapidly changing sessions", [] {
        Fixture f;
        f.pipeline.RecordRumbleFailure(f.pad.get(), 0, 0, .8f, .4f);
        auto collections = diagnosticCollections;
        f.pipeline.FlushRumbleDiagnostics();
        check(diagnosticCollections == collections + 1 && !f.pipeline.m_rumbleDiagnosticsPending,
              "initial failure was not collected");
        f.pipeline.RecordRumbleFailure(f.pad.get(), 0, 0, .4f, .8f);
        testNow += 4999;
        f.pipeline.FlushRumbleDiagnostics();
        check(diagnosticCollections == collections + 1 && f.pipeline.m_rumbleDiagnosticsPending,
              "environment collection ignored its throttle");
        testNow += 1;
        f.pipeline.FlushRumbleDiagnostics();
        check(diagnosticCollections == collections + 2 && !f.pipeline.m_rumbleDiagnosticsPending,
              "pending failure did not flush after throttle expired");
    });
    test("failure automatically captures exactly two spaced followups", [] {
        Fixture f;
        f.pipeline.RecordRumbleFailure(f.pad.get(), 0, 0, .8f, 0);
        const auto collections = diagnosticCollections;
        f.pipeline.FlushRumbleDiagnostics();
        testNow += 4999;
        f.pipeline.FlushRumbleDiagnostics();
        check(diagnosticCollections == collections + 1, "followup ran before throttle");
        testNow += 1;
        f.pipeline.FlushRumbleDiagnostics();
        testNow += 5000;
        f.pipeline.FlushRumbleDiagnostics();
        check(diagnosticCollections == collections + 3, "automatic followups missing");
        testNow += 5000;
        f.pipeline.FlushRumbleDiagnostics();
        check(diagnosticCollections == collections + 3, "diagnostic followups never stopped");
    });
    test("muted trigger requests do not report an unavailable endpoint", [] {
        Fixture f(false, false);
        f.pipeline.m_rumbleTriggerEnabled = false;
        f.pipeline.UpdateManualRumble(.1f, .2f, .8f, .4f);
        check(!f.pipeline.m_rumbleDiagnosticsPending && f.pipeline.m_rumbleFailureCount == 0,
              "intentional mute was classified as a failure");
    });
    test("session rejection logs are throttled and valid commands are not rejected", [] {
        Fixture f;
        auto logs = logCount;
        check(!f.pipeline.IsRumbleSessionCurrent(""), "missing session accepted");
        check(!f.pipeline.IsRumbleSessionCurrent("stale"), "stale session accepted");
        check(f.pipeline.m_rejectedRumbleSessionCount == 2 && logCount == logs + 1,
              "rejected commands were not counted or flooded logs");
        check(f.pipeline.IsRumbleSessionCurrent(std::to_string(f.pipeline.m_rumbleSession)),
              "current session rejected");
        testNow += 5000;
        f.pipeline.IsRumbleSessionCurrent("stale");
        check(logCount == logs + 2, "rejection summary did not resume after throttle");
    });
    std::cout << passed << " passed; " << failed << " failed\n";
    return failed ? 1 : 0;
}
"""

DIAGNOSTICS_SMOKE = r"""
#include <windows.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include "InputDiagnostics.h"
#include "GameInputHelper.h"
#include "DeviceFeatures.h"
#include "InputDiagnostics.cpp"

// 故意模拟运行库创建失败，验证错误可导出，不依赖当前机器连接的手柄。
extern "C" HRESULT __stdcall GameInputInitialize(REFIID, void** result) {
    *result = nullptr;
    return E_ACCESSDENIED;
}
void LogToFrontend(const std::string&, const std::string&) {}
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
int main() try {
    using namespace rapidjson;
    DeviceFeatureContext context;
    auto features = ResolveDeviceFeatures(context);
    require(features.gripRumble == false && features.leftTriggerRumble == false, "split generic HID advertised rumble");
    context.nativeRumble = context.nativeMotion = context.nativeAdaptiveTriggers = true;
    features = ResolveDeviceFeatures(context);
    require(features.gripRumble == true && features.leftTriggerRumble == false && features.motion &&
            features.gyroCalibration && features.adaptiveTriggers, "native HID features were blocked");
    context = {};
    context.protocol = GamepadProtocol::XInput;
    context.source = DataSource::XInput;
    context.xinputOutput = true;
    features = ResolveDeviceFeatures(context);
    require(features.gripRumble == true && features.leftTriggerRumble == false && !features.statsOnly && features.rawLatency,
            "split XInput features incorrect");
    context = {};
    context.protocol = GamepadProtocol::DirectInput;
    features = ResolveDeviceFeatures(context);
    require(features.gripRumble == false && !features.statsOnly && !features.rawLatency &&
            std::string(features.rumbleReason) == "not_implemented", "DirectInput advertised unimplemented output");
    context = {};
    context.protocol = GamepadProtocol::GameInput;
    context.source = DataSource::GameInput;
    context.gameInputOutput = true;
    require(std::string(ResolveDeviceFeatures(context).rumbleReason) == "no_endpoint", "missing endpoint not explained");
    context.gameInputRuntimeUnsupported = true;
    context.xinputOutput = true;
    features = ResolveDeviceFeatures(context);
    require(features.gripRumble == true && features.leftTriggerRumble == false &&
            std::string(features.rumbleReason) == "gameinput_runtime_unsupported", "old GameInput runtime not explained");
    context = {};
    context.protocol = GamepadProtocol::HID;
    context.source = DataSource::Auto;
    context.gameInputOutput = true;
    context.gameInputRuntimeUnsupported = true;
    context.xinputOutput = true;
    features = ResolveDeviceFeatures(context);
    require(features.gripRumble == true && features.leftTriggerRumble == false &&
            std::string(features.rumbleReason).empty(), "old runtime blamed for a non-Xbox Auto HID entry");
    context.xboxLayout = true;
    features = ResolveDeviceFeatures(context);
    require(features.gripRumble == true && features.leftTriggerRumble == false &&
            std::string(features.rumbleReason) == "gameinput_runtime_unsupported",
            "Xbox Auto HID entry did not explain missing/old GameInput runtime");
    context.source = DataSource::XInput;
    features = ResolveDeviceFeatures(context);
    require(std::string(features.rumbleReason).empty(), "explicit XInput route blamed GameInput runtime");
    context.source = DataSource::GameInput;
    features = ResolveDeviceFeatures(context);
    require(std::string(features.rumbleReason) == "gameinput_runtime_unsupported", "explicit GameInput route not explained");
    context = {};
    context.protocol = GamepadProtocol::GameInput;
    context.source = DataSource::GameInput;
    context.gameInputOutput = true;
    context.gameInputRuntimeUnsupported = false;
    context.xinputOutput = false;
    context.gameInputEndpoint = true;
    for (unsigned motors : {0u, 3u, 7u, 11u, 15u}) {
        context.gameInputMotors = motors;
        features = ResolveDeviceFeatures(context);
        require(features.gripRumble == ((motors & 3) != 0) && features.leftTriggerRumble == ((motors & 4) != 0) &&
                features.rightTriggerRumble == ((motors & 8) != 0), "GameInput motor mask lost");
    }
    context.gameInputMotion = true;
    features = ResolveDeviceFeatures(context);
    require(features.motion && !features.gyroCalibration && !features.adaptiveTriggers, "GameInput inferred HID-only features");
    context = {};
    context.protocol = GamepadProtocol::SteamInput;
    context.source = DataSource::SteamInput;
    context.steamOutput = context.steamMotion = true;
    features = ResolveDeviceFeatures(context);
    require(!features.gripRumble.has_value() && !features.leftTriggerRumble.has_value() && features.motion &&
            !features.gyroCalibration && !features.statsOnly && !features.rawLatency, "Steam capability uncertainty lost");
    std::cout << "PASS native protocol feature availability matrix\n";
    ServiceProgressObservation observation;
    SERVICE_STATUS_PROCESS status = {};
    status.dwCurrentState = SERVICE_STOP_PENDING;
    status.dwProcessId = 123;
    status.dwCheckPoint = 1;
    status.dwWaitHint = 6000;
    UpdateServiceProgress(status, 100, observation);
    require(!observation.suspectedStalled, "first observation claimed a stalled service");
    UpdateServiceProgress(status, 5100, observation);
    require(!observation.suspectedStalled, "service marked stalled before wait hint elapsed");
    UpdateServiceProgress(status, 10100, observation);
    require(observation.suspectedStalled && observation.noProgressMs == 10000,
            "unchanged pending service was not detected");
    ++status.dwCheckPoint;
    UpdateServiceProgress(status, 11100, observation);
    require(!observation.suspectedStalled && observation.noProgressMs == 0,
            "checkpoint progress did not clear stalled suspicion");
    status.dwProcessId = 124;
    UpdateServiceProgress(status, 21100, observation);
    require(!observation.suspectedStalled && observation.sampleCount == 1,
            "new service process inherited stale observation");
    UpdateServiceProgress(status, 61100, observation);
    require(!observation.suspectedStalled && observation.sampleCount == 1,
            "long sampling gap was treated as continuous observation");
    status.dwCurrentState = SERVICE_RUNNING;
    UpdateServiceProgress(status, 71100, observation);
    UpdateServiceProgress(status, 81100, observation);
    require(!observation.suspectedStalled, "running service marked stalled");

    // 恢复判定必须与结论严格对应：过渡态暂停重建，稳定态放行，查询失败放行并留错误码。
    for (const unsigned settled : { SERVICE_STOPPED, SERVICE_RUNNING, SERVICE_PAUSED }) {
        const auto health = EvaluateServiceHealth(settled, ERROR_SUCCESS);
        require(health.recoveryAllowed && health.state == settled && health.queryError == ERROR_SUCCESS,
                "settled service state must allow runtime recovery");
    }
    for (const unsigned pending : { SERVICE_START_PENDING, SERVICE_STOP_PENDING,
                                    SERVICE_CONTINUE_PENDING, SERVICE_PAUSE_PENDING }) {
        const auto health = EvaluateServiceHealth(pending, ERROR_SUCCESS);
        require(!health.recoveryAllowed && health.state == pending,
                "pending service state must pause runtime recovery");
    }
    const auto unknown = EvaluateServiceHealth(0, ERROR_ACCESS_DENIED);
    require(unknown.recoveryAllowed && unknown.queryError == ERROR_ACCESS_DENIED,
            "unqueryable service state must not block runtime recovery");

    Document before;
    before.Parse(g_gameInputHelper.GetDiagnosticsJSON(GUID_NULL).c_str());
    require(!before.HasParseError() && !before["initialized"].GetBool(), "uninitialized report missing");
    require(std::string(before["resolution"].GetString()) == "not_initialized", "incorrect resolution");
    require(before["endpoints"].Empty(), "uninitialized helper invented endpoints");
    require(!g_gameInputHelper.Initialize(), "simulated initialization should fail");
    Document after;
    after.Parse(g_gameInputHelper.GetDiagnosticsJSON(GUID_NULL).c_str());
    require(after["initializationHresult"].GetUint() == static_cast<unsigned>(E_ACCESSDENIED),
            "initialization failure HRESULT was lost");

    // 加载系统原版 DLL 作为实际模块快照的验证对象，不调用任何输出 API。
    HMODULE xinput = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    require(xinput != nullptr, "could not load the system XInput DLL");
    Document document(kObjectType);
    auto environment = CollectInputEnvironment(document.GetAllocator());
    require(environment["osVersionStatus"].GetUint() == 0 && environment["osBuild"].GetUint() > 0,
            "OS version query failed");
    require(environment["loadedModules"]["error"].GetUint() == 0, "module enumeration failed");
    bool found = false;
    for (const auto& module : environment["loadedModules"]["entries"].GetArray()) {
        if (_stricmp(module["name"].GetString(), "xinput1_4.dll") == 0) {
            found = module["path"].GetStringLength() > 0 && module["error"].GetUint() == 0 &&
                module["version"].GetStringLength() > 0;
        }
    }
    require(found, "loaded DLL path or file version is missing");
    const auto& services = environment["gameInputServices"];
    require(services["error"].IsUint() && services["entries"].IsArray(), "service errors are not explicit");
    for (const auto& service : services["entries"].GetArray()) {
        require(service["state"].IsUint() && service["configError"].IsUint(), "service diagnostics incomplete");
        require(service["checkPoint"].IsUint() && service["waitHintMs"].IsUint() &&
            service["stateName"].IsString() && service["suspectedStalled"].IsBool() &&
            service["observationCount"].IsUint() && service["observedNoProgressMs"].IsUint64(),
            "service progress diagnostics missing");
        if (service["configError"].GetUint() == 0)
            require(service["startType"].IsUint() && service["binaryPath"].IsString(), "service config missing");
    }
    require(environment["processId"].GetUint() == GetCurrentProcessId(), "process context mismatch");
    FreeLibrary(xinput);
    std::cout << "PASS native diagnostic JSON, initialization errors, loaded DLL versions, services and OS context\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << "FAIL native diagnostics or features: " << error.what() << '\n';
    return 1;
}
"""


def main():
    helper = [
        "GameInputHelper::DeviceEntry* GameInputHelper::FindRumbleDeviceLocked",
        "uint64_t GameInputHelper::GetRumbleGeneration",
        "bool GameInputHelper::GetRumbleCapabilities",
        "bool GameInputHelper::SetRumble",
    ]
    pipeline = [
        "ResetRumbleOutput", "SyncRumbleTarget", "InternalSetVibration",
        "SetRumbleChannels", "StopAllVibration", "UpdateTriggerLinkageState",
        "UpdateManualRumble", "TickManualRumbleKeepAlive",
        "RecordRumbleFailure", "FlushRumbleDiagnostics",
    ]
    bodies = "".join(function("src/GameInputHelper.cpp", name) for name in helper)
    bodies += function("src/DataPipeline.cpp", "bool DataPipeline::IsRumbleSessionCurrent")
    bodies += "".join(function("src/DataPipeline.cpp", f"void DataPipeline::{name}") for name in pipeline)
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    installation = subprocess.check_output([
        str(vswhere), "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
        "-property", "installationPath",
    ], text=True).strip()
    if not installation:
        raise RuntimeError("MSVC C++ tools were not found")
    setup = Path(installation) / "Common7/Tools/VsDevCmd.bat"
    output = subprocess.check_output(
        f'cmd.exe /d /s /c ""{setup}" -no_logo -arch=x64 >nul && set"',
        text=True, errors="replace",
    )
    environment = dict(os.environ)
    for line in output.splitlines():
        key, separator, value = line.partition("=")
        if separator and key:
            environment[key] = value
    with tempfile.TemporaryDirectory(prefix="cm-rumble-tests-") as directory:
        source = Path(directory) / "rumble_tests.cpp"
        source.write_text(HARNESS.replace("// 生产函数插入点", bodies), encoding="utf-8")
        compiler = Path(installation) / "VC/Tools/MSVC"
        compiler = sorted(compiler.glob("*/bin/Hostx64/x64/cl.exe"))[-1]
        subprocess.run([str(compiler), "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/W4", "/WX", str(source)],
                       cwd=directory, env=environment, check=True)
        subprocess.run([str(Path(directory) / "rumble_tests.exe")], check=True)
        diagnostics_source = Path(directory) / "diagnostics_tests.cpp"
        diagnostics_source.write_text(DIAGNOSTICS_SMOKE, encoding="utf-8")
        subprocess.run([
            str(compiler), "/nologo", "/std:c++20", "/EHsc", "/utf-8", "/W3",
            "/I" + str(ROOT / "include"), "/I" + str(ROOT / "src"), "/Fediagnostics_tests.exe",
            str(diagnostics_source), str(ROOT / "src/GameInputHelper.cpp"),
            "/link", "user32.lib", "ole32.lib",
        ], cwd=directory, env=environment, check=True)
        subprocess.run([str(Path(directory) / "diagnostics_tests.exe")], check=True)


if __name__ == "__main__":
    main()
