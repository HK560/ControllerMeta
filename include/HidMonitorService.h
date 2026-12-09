#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

class GamepadManager;
class IGamepad;

// Isolated HID monitor pipeline.
// Keeps heavy HID diagnostics off the normal gamepad_data hot path.
class HidMonitorService {
public:
    static HidMonitorService& Get();

    void Initialize(GamepadManager* gamepadManager);
    void Shutdown();

    void SetEnabled(bool enabled);
    bool IsEnabled() const { return m_enabled.load(std::memory_order_relaxed); }

    void NotifyRuntimeUpdate(IGamepad* device);
    void NotifyDeviceContextChanged();
    void RequestSnapshot();
    void RequestFeatureProbe();
    void FlushPendingUiMessages();

private:
    HidMonitorService() = default;

    void WorkerMain();
    void PostSnapshotForActiveDevice();
    void PostFeatureProbeForActiveDevice();
    void PostEmptySnapshot(bool enabled);
    void QueueSnapshotMessage(std::string json);
    void QueueProbeMessage(std::string json);

    GamepadManager* m_gamepadManager = nullptr;

    std::atomic<bool> m_enabled { false };
    std::atomic<bool> m_running { false };

    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_worker;

    bool m_runtimeDirty = false;
    bool m_snapshotRequested = false;
    bool m_probeRequested = false;
    uint64_t m_lastSnapshotTickMs = 0;
    std::string m_targetDevicePath;
    std::string m_pendingSnapshotJson;
    std::string m_pendingProbeJson;
    bool m_hasPendingSnapshot = false;
    bool m_hasPendingProbe = false;
};
