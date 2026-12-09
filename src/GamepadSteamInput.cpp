#include "GamepadSteamInput.h"
#include <algorithm>
#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;

namespace {

std::string LayoutFromTypeName(const std::string& typeName) {
    std::string lower = typeName;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)::tolower(c); });
    if (lower.find("playstation") != std::string::npos || lower.find("ps") != std::string::npos) {
        return "playstation";
    }
    if (lower.find("switch") != std::string::npos || lower.find("joy-con") != std::string::npos || lower.find("nintendo") != std::string::npos) {
        return "nintendo";
    }
    return "xbox";
}

} // namespace

GamepadSteamInput::GamepadSteamInput(const SteamControllerInfo& info)
    : m_info(info) {
    SetDataSource(DataSource::SteamInput);
}

void GamepadSteamInput::UpdateInfo(const SteamControllerInfo& info) {
    m_info = info;
    SetDataSource(DataSource::SteamInput);
}

std::string GamepadSteamInput::GetName() const {
    if (!m_info.typeName.empty()) {
        return m_info.typeName + " (Steam Input)";
    }
    return "Steam Input Controller";
}

std::string GamepadSteamInput::GetLayoutType() const {
    return LayoutFromTypeName(m_info.typeName);
}

std::string GamepadSteamInput::GetDevicePath() const {
    return "SteamInput\\" + std::to_string(m_info.handle);
}

std::string GamepadSteamInput::GetStateJSON() {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("type", "gamepad_data", a);
    d.AddMember("connected", IsConnected(), a);
    d.AddMember("deviceName", Value(GetName().c_str(), a), a);
    d.AddMember("protocol", "SteamInput", a);
    d.AddMember("dataSource", "steaminput", a);
    d.AddMember("steamInputActive", m_info.handle != 0, a);
    d.AddMember("steamInputSupported", m_info.handle != 0, a);
    const std::string steamHandle = std::to_string(m_info.handle);
    d.AddMember("steamHandle", Value(steamHandle.c_str(), a), a);
    const std::string layout = GetLayoutType();
    d.AddMember("layoutType", Value(layout.c_str(), a), a);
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

void GamepadSteamInput::SetVibration(float leftMotor, float rightMotor) {
    SteamService().SetVibration(m_info.handle, leftMotor, rightMotor);
}

bool GamepadSteamInput::IsConnected() const {
    if (!SteamService().IsAvailable() || !m_info.handle) {
        return false;
    }
    return SteamService().FindByHandle(m_info.handle).IsValid();
}

std::string GamepadSteamInput::GetDeviceInfoJSON() const {
    Document d;
    d.SetObject();
    auto& a = d.GetAllocator();

    d.AddMember("vid", 0, a);
    d.AddMember("pid", 0, a);
    d.AddMember("productName", Value(GetName().c_str(), a), a);
    d.AddMember("manufacturer", "Valve Steam Input", a);
    d.AddMember("version", 0, a);
    d.AddMember("protocol", "SteamInput", a);
    d.AddMember("steamInputSupported", true, a);
    const std::string steamHandle = std::to_string(m_info.handle);
    d.AddMember("steamHandle", Value(steamHandle.c_str(), a), a);
    d.AddMember("steamType", Value(m_info.typeName.c_str(), a), a);
    d.AddMember("steamTypeId", m_info.typeId, a);
    d.AddMember("steamGamepadIndex", m_info.gamepadIndex, a);

    StringBuffer buf;
    Writer<StringBuffer> w(buf);
    d.Accept(w);
    return buf.GetString();
}
