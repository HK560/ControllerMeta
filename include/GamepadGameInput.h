#pragma once

#include "GameInputHelper.h"
#include "IGamepad.h"

#include <mutex>
#include <string>

class GamepadGameInput final : public IGamepad {
public:
    explicit GamepadGameInput(GameInputHelper::DeviceSnapshot snapshot);

    void UpdateSnapshot(GameInputHelper::DeviceSnapshot snapshot);

    std::string GetName() const override;
    GamepadProtocol GetProtocol() const override { return GamepadProtocol::GameInput; }
    std::string GetDevicePath() const override;
    std::string GetStateJSON() override;
    void SetVibration(float leftMotor, float rightMotor) override;
    bool IsConnected() const override;
    std::string GetDeviceInfoJSON() const override;
    DataSource GetDataSource() const override { return DataSource::GameInput; }
    void SetDataSource(DataSource) override { IGamepad::SetDataSource(DataSource::GameInput); }

    GUID GetContainerId() const override { return Snapshot().containerId; }
    uint16_t GetVendorId() const override { return Snapshot().vendorId; }
    uint16_t GetProductId() const override { return Snapshot().productId; }
    std::string GetDriverName() const override { return Snapshot().displayName; }

private:
    GameInputHelper::DeviceSnapshot Snapshot() const;

    mutable std::mutex m_mutex;
    GameInputHelper::DeviceSnapshot m_snapshot;
};
