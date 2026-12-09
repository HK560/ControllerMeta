#include "HidMonitorService.h"

#include <Windows.h>
#include <chrono>

#include "AppHost.h"
#include "GamepadManager.h"
#include "IGamepad.h"
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;

extern HWND g_hwnd;

namespace {
uint64_t GetTickMs() {
    return GetTickCount64();
}

std::shared_ptr<IGamepad> FindMonitorDevice(GamepadManager* gamepadManager) {
    if (!gamepadManager) {
        return nullptr;
    }

    auto active = gamepadManager->GetActiveDevice();
    if (active && active->SupportsHidMonitor()) {
        return active;
    }

    auto devices = gamepadManager->GetAllDevices();
    for (const auto& device : devices) {
        if (device && device->SupportsHidMonitor()) {
            return device;
        }
    }

    return nullptr;
}
}

HidMonitorService& HidMonitorService::Get() {
    static HidMonitorService instance;
    return instance;
}

void HidMonitorService::Initialize(GamepadManager* gamepadManager) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_gamepadManager = gamepadManager;
    if (m_running.load(std::memory_order_relaxed)) {
        return;
    }
    m_running.store(true, std::memory_order_relaxed);
    m_worker = std::thread(&HidMonitorService::WorkerMain, this);
}

void HidMonitorService::Shutdown() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_running.store(false, std::memory_order_relaxed);
        m_runtimeDirty = false;
        m_snapshotRequested = false;
        m_probeRequested = false;
        m_targetDevicePath.clear();
    }
    m_cv.notify_all();
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

void HidMonitorService::SetEnabled(bool enabled) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_enabled.store(enabled, std::memory_order_relaxed);
        m_runtimeDirty = false;
        m_snapshotRequested = enabled;
        m_probeRequested = false;
        m_targetDevicePath.clear();
        m_lastSnapshotTickMs = 0;
    }
    m_cv.notify_all();
    if (!enabled) {
        PostEmptySnapshot(false);
    }
}

void HidMonitorService::NotifyRuntimeUpdate(IGamepad* device) {
    if (!device || !m_enabled.load(std::memory_order_relaxed)) {
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_targetDevicePath.empty() && device->GetDevicePath() != m_targetDevicePath) {
        return;
    }
    m_runtimeDirty = true;
    m_cv.notify_all();
}

void HidMonitorService::NotifyDeviceContextChanged() {
    if (!m_enabled.load(std::memory_order_relaxed)) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshotRequested = true;
        m_targetDevicePath.clear();
    }
    m_cv.notify_all();
}

void HidMonitorService::RequestSnapshot() {
    if (!m_enabled.load(std::memory_order_relaxed)) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshotRequested = true;
    }
    m_cv.notify_all();
}

void HidMonitorService::RequestFeatureProbe() {
    if (!m_enabled.load(std::memory_order_relaxed)) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_probeRequested = true;
    }
    m_cv.notify_all();
}

void HidMonitorService::WorkerMain() {
    std::unique_lock<std::mutex> lock(m_mutex);
    while (m_running.load(std::memory_order_relaxed)) {
        m_cv.wait(lock, [&]() {
            return !m_running.load(std::memory_order_relaxed) ||
                   m_snapshotRequested ||
                   m_probeRequested ||
                   (m_enabled.load(std::memory_order_relaxed) && m_runtimeDirty);
        });
        if (!m_running.load(std::memory_order_relaxed)) {
            break;
        }

        const bool doProbe = m_probeRequested;
        const bool doSnapshot = m_snapshotRequested || m_runtimeDirty;
        m_probeRequested = false;
        m_snapshotRequested = false;
        m_runtimeDirty = false;

        const uint64_t now = GetTickMs();
        const uint64_t elapsed = now - m_lastSnapshotTickMs;
        const bool shouldThrottle = doSnapshot && !doProbe && elapsed < 16;
        lock.unlock();

        if (shouldThrottle) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16 - elapsed));
        }

        if (doSnapshot && m_enabled.load(std::memory_order_relaxed)) {
            PostSnapshotForActiveDevice();
            lock.lock();
            m_lastSnapshotTickMs = GetTickMs();
            lock.unlock();
        }

        if (doProbe && m_enabled.load(std::memory_order_relaxed)) {
            PostFeatureProbeForActiveDevice();
        }

        lock.lock();
    }
}

void HidMonitorService::PostSnapshotForActiveDevice() {
    if (!m_gamepadManager) {
        PostEmptySnapshot(true);
        return;
    }

    auto active = FindMonitorDevice(m_gamepadManager);
    if (!active) {
        PostEmptySnapshot(true);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_targetDevicePath = active->GetDevicePath();
    }

    std::string data = active->GetHidMonitorSnapshotJSON();
    Document parsed;
    parsed.Parse(data.c_str());

    Document resp;
    resp.SetObject();
    auto& a = resp.GetAllocator();
    auto addBool = [&](Value& obj, const char* name, bool v) {
        Value key(name, a);
        Value val;
        val.SetBool(v);
        obj.AddMember(key.Move(), val.Move(), a);
    };
    auto addString = [&](Value& obj, const char* name, const char* v) {
        Value key(name, a);
        Value val(v, a);
        obj.AddMember(key.Move(), val.Move(), a);
    };

    addString(resp, "type", "hid_monitor_data");
    if (!parsed.HasParseError() && parsed.IsObject()) {
        Value dataValue(kObjectType);
        dataValue.CopyFrom(parsed, a);
        if (!dataValue.HasMember("enabled")) {
            addBool(dataValue, "enabled", true);
        }
        if (!dataValue.HasMember("connected")) {
            addBool(dataValue, "connected", true);
        }
        if (!dataValue.HasMember("unsupported")) {
            addBool(dataValue, "unsupported", false);
        }
        resp.AddMember(Value("data", a).Move(), dataValue.Move(), a);
    } else {
        Value fallback(kObjectType);
        addBool(fallback, "enabled", true);
        addBool(fallback, "connected", true);
        addBool(fallback, "unsupported", false);
        addString(fallback, "error", "Invalid HID monitor snapshot.");
        resp.AddMember(Value("data", a).Move(), fallback.Move(), a);
    }

    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    resp.Accept(writer);
    QueueSnapshotMessage(buf.GetString());
}

void HidMonitorService::PostFeatureProbeForActiveDevice() {
    if (!m_gamepadManager) {
        return;
    }

    auto active = FindMonitorDevice(m_gamepadManager);
    if (!active) {
        Document resp;
        resp.SetObject();
        auto& a = resp.GetAllocator();
        auto addString = [&](Value& obj, const char* name, const char* v) {
            Value key(name, a);
            Value val(v, a);
            obj.AddMember(key.Move(), val.Move(), a);
        };
        addString(resp, "type", "hid_monitor_probe_result");
        Value data(kObjectType);
        addString(data, "error", "No HID device is currently available for monitoring.");
        resp.AddMember(Value("data", a).Move(), data.Move(), a);
        StringBuffer buf;
        Writer<StringBuffer> writer(buf);
        resp.Accept(writer);
        QueueProbeMessage(buf.GetString());
        return;
    }

    std::string data = active->ProbeHidFeatureReportsJSON();
    Document parsed;
    parsed.Parse(data.c_str());

    Document resp;
    resp.SetObject();
    auto& a = resp.GetAllocator();
    auto addString = [&](Value& obj, const char* name, const char* v) {
        Value key(name, a);
        Value val(v, a);
        obj.AddMember(key.Move(), val.Move(), a);
    };
    addString(resp, "type", "hid_monitor_probe_result");
    if (!parsed.HasParseError() && parsed.IsObject()) {
        Value dataValue(kObjectType);
        dataValue.CopyFrom(parsed, a);
        resp.AddMember(Value("data", a).Move(), dataValue.Move(), a);
    } else {
        Value fallback(kObjectType);
        addString(fallback, "error", "Invalid HID monitor probe payload.");
        resp.AddMember(Value("data", a).Move(), fallback.Move(), a);
    }

    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    resp.Accept(writer);
    QueueProbeMessage(buf.GetString());
}

void HidMonitorService::PostEmptySnapshot(bool enabled) {
    Document resp;
    resp.SetObject();
    auto& a = resp.GetAllocator();
    auto addBool = [&](Value& obj, const char* name, bool v) {
        Value key(name, a);
        Value val;
        val.SetBool(v);
        obj.AddMember(key.Move(), val.Move(), a);
    };
    auto addString = [&](Value& obj, const char* name, const char* v) {
        Value key(name, a);
        Value val(v, a);
        obj.AddMember(key.Move(), val.Move(), a);
    };

    addString(resp, "type", "hid_monitor_data");

    Value data(kObjectType);
    addBool(data, "enabled", enabled);
    addBool(data, "connected", false);
    addBool(data, "unsupported", true);
    addString(data, "error", enabled ? "No HID-capable device is currently selected or available." : "");
    resp.AddMember(Value("data", a).Move(), data.Move(), a);

    StringBuffer buf;
    Writer<StringBuffer> writer(buf);
    resp.Accept(writer);
    QueueSnapshotMessage(buf.GetString());
}

void HidMonitorService::QueueSnapshotMessage(std::string json) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pendingSnapshotJson = std::move(json);
        m_hasPendingSnapshot = true;
    }
    if (g_hwnd) {
        PostMessage(g_hwnd, WM_APP + 3, 0, 0);
    }
}

void HidMonitorService::QueueProbeMessage(std::string json) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pendingProbeJson = std::move(json);
        m_hasPendingProbe = true;
    }
    if (g_hwnd) {
        PostMessage(g_hwnd, WM_APP + 3, 0, 0);
    }
}

void HidMonitorService::FlushPendingUiMessages() {
    std::string snapshotJson;
    std::string probeJson;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_hasPendingSnapshot) {
            snapshotJson.swap(m_pendingSnapshotJson);
            m_hasPendingSnapshot = false;
        }
        if (m_hasPendingProbe) {
            probeJson.swap(m_pendingProbeJson);
            m_hasPendingProbe = false;
        }
    }

    if (!snapshotJson.empty()) {
        PostJson(snapshotJson);
    }
    if (!probeJson.empty()) {
        PostJson(probeJson);
    }
}
