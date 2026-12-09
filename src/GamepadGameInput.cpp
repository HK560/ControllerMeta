#include "GamepadGameInput.h"

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

#include <cstdio>
#include <utility>

using namespace rapidjson;

namespace {

std::string GuidToCompactString(const GUID& guid) {
    char buffer[33];
    std::snprintf(
        buffer,
        sizeof(buffer),
        "%08lX%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X",
        static_cast<unsigned long>(guid.Data1),
        static_cast<unsigned>(guid.Data2),
        static_cast<unsigned>(guid.Data3),
        static_cast<unsigned>(guid.Data4[0]),
        static_cast<unsigned>(guid.Data4[1]),
        static_cast<unsigned>(guid.Data4[2]),
        static_cast<unsigned>(guid.Data4[3]),
        static_cast<unsigned>(guid.Data4[4]),
        static_cast<unsigned>(guid.Data4[5]),
        static_cast<unsigned>(guid.Data4[6]),
        static_cast<unsigned>(guid.Data4[7]));
    return buffer;
}

std::string FormatGameInputName(const GameInputHelper::DeviceSnapshot& snapshot) {
    if (!snapshot.displayName.empty()) {
        return snapshot.displayName + " (GameInput)";
    }

    char buffer[80];
    std::snprintf(
        buffer,
        sizeof(buffer),
        "GameInput Controller (VID:%04X PID:%04X)",
        static_cast<unsigned>(snapshot.vendorId),
        static_cast<unsigned>(snapshot.productId));
    return buffer;
}

bool IsSnapshotConnected(const GameInputHelper::DeviceSnapshot& current) {
    if (current.id.empty()) {
        return false;
    }

    const auto snapshots = g_gameInputHelper.GetDeviceSnapshots();
    for (const auto& snapshot : snapshots) {
        if (snapshot.id == current.id) {
            return true;
        }
    }
    return false;
}

} // namespace

GamepadGameInput::GamepadGameInput(GameInputHelper::DeviceSnapshot snapshot)
    : m_snapshot(std::move(snapshot)) {
    SetDataSource(DataSource::GameInput);
}

void GamepadGameInput::UpdateSnapshot(GameInputHelper::DeviceSnapshot snapshot) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot = std::move(snapshot);
    }
    SetDataSource(DataSource::GameInput);
}

GameInputHelper::DeviceSnapshot GamepadGameInput::Snapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_snapshot;
}

std::string GamepadGameInput::GetName() const {
    return FormatGameInputName(Snapshot());
}

std::string GamepadGameInput::GetDevicePath() const {
    return "GameInput\\" + Snapshot().id;
}

std::string GamepadGameInput::GetStateJSON() {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    const auto snapshot = Snapshot();
    const std::string name = FormatGameInputName(snapshot);
    d.AddMember("type", "gamepad_data", a);
    d.AddMember("connected", IsSnapshotConnected(snapshot), a);
    d.AddMember("deviceName", Value(name.c_str(), a), a);
    d.AddMember("protocol", "GameInput", a);
    d.AddMember("dataSource", "gameinput", a);
    d.AddMember("gameInputActive", false, a);
    d.AddMember("gameInputSupported", true, a);
    d.AddMember("deviceId", Value(snapshot.id.c_str(), a), a);
    d.AddMember("reportRate", 0.0, a);
    d.AddMember("latency", 0.0, a);
    d.AddMember("jitter", 0.0, a);
    d.AddMember("buttons", 0, a);
    d.AddMember("triggerL", 0, a);
    d.AddMember("triggerR", 0, a);

    Value left(kArrayType);
    Value right(kArrayType);
    d.AddMember("leftStick", left, a);
    d.AddMember("rightStick", right, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}

void GamepadGameInput::SetVibration(float leftMotor, float rightMotor) {
    const auto snapshot = Snapshot();
    g_gameInputHelper.SetRumble(snapshot.containerId, leftMotor, rightMotor, leftMotor, rightMotor);
}

bool GamepadGameInput::IsConnected() const {
    return IsSnapshotConnected(Snapshot());
}

std::string GamepadGameInput::GetDeviceInfoJSON() const {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    const auto snapshot = Snapshot();
    const std::string name = FormatGameInputName(snapshot);
    const std::string containerId = GuidToCompactString(snapshot.containerId);
    d.AddMember("vid", static_cast<int>(snapshot.vendorId), a);
    d.AddMember("pid", static_cast<int>(snapshot.productId), a);
    d.AddMember("productName", Value(name.c_str(), a), a);
    d.AddMember("manufacturer", "Microsoft GameInput", a);
    d.AddMember("version", static_cast<int>(snapshot.revisionNumber), a);
    d.AddMember("protocol", "GameInput", a);
    d.AddMember("gameInputSupported", true, a);
    d.AddMember("deviceId", Value(snapshot.id.c_str(), a), a);
    d.AddMember("pnpPath", Value(snapshot.pnpPath.c_str(), a), a);
    d.AddMember("containerId", Value(containerId.c_str(), a), a);
    d.AddMember("supportedInput", static_cast<uint32_t>(snapshot.supportedInput), a);
    d.AddMember("supportedRumbleMotors", static_cast<uint32_t>(snapshot.supportedRumbleMotors), a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}
