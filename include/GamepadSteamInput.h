#pragma once
#include "IGamepad.h"
#include "ISteamService.h"
#include <cstdint>
#include <string>

class GamepadSteamInput final : public IGamepad {
public:
    explicit GamepadSteamInput(const SteamControllerInfo& info);

    void UpdateInfo(const SteamControllerInfo& info);

    std::string GetName() const override;
    std::string GetLayoutType() const override;
    GamepadProtocol GetProtocol() const override { return GamepadProtocol::SteamInput; }
    std::string GetDevicePath() const override;
    std::string GetStateJSON() override;
    void SetVibration(float leftMotor, float rightMotor) override;
    bool IsConnected() const override;
    std::string GetDeviceInfoJSON() const override;
    DataSource GetDataSource() const override { return DataSource::SteamInput; }
    void SetDataSource(DataSource) override { IGamepad::SetDataSource(DataSource::SteamInput); }

    uint64_t GetSteamInputHandle() const override { return m_info.handle; }
    void SetSteamInputHandle(uint64_t handle) override { m_info.handle = handle; }
    int GetTypeId() const { return m_info.typeId; }
    std::string GetTypeName() const { return m_info.typeName; }
    int GetGamepadIndex() const { return m_info.gamepadIndex; }

private:
    SteamControllerInfo m_info;
};
