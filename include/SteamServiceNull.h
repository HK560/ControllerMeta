#pragma once
#include "ISteamService.h"

class SteamServiceNull final : public ISteamService {
public:
    std::unique_lock<std::mutex> LockMutex() override {
        return std::unique_lock<std::mutex>(m_nullMutex);
    }
    void StartHighFrequencyPolling() override {}
    void StopHighFrequencyPolling() override {}
    SteamActionHandleSnapshot GetActionHandleSnapshot() const override { return {}; }

    bool RestartIfNecessary() override { return false; }
    bool Init()     override { return false; }
    void Shutdown() override {}
    void Update()   override {}
    bool IsAvailable() const override { return false; }
    bool IsSteamBuild() const override { return false; }
    uint64_t GetSteamId64() const override { return 0; }
    bool EnsureSteamInputVdfInstalled() override { return false; }

    std::vector<SteamControllerInfo> GetControllers() const override { return {}; }
    SteamControllerInfo FindByHandle(uint64_t) const override { return {}; }
    SteamControllerInfo FindByVidPid(uint16_t, uint16_t) const override { return {}; }

    void InitInputActions() override {}
    SteamInputState GetInputState(uint64_t) const override { return {}; }

    SteamMotionData GetMotionData(uint64_t) const override { return {}; }

    void UnlockAchievement(const char*) override {}
    bool IsAchievementUnlocked(const char*) const override { return false; }

    bool SaveSettingsToCloud(const std::string&) override { return false; }
    bool LoadSettingsFromCloud(std::string&) override { return false; }

    bool IsDlcOwned(uint32_t) const override { return false; }

    void ActivateOverlay(const char*) override {}
    void ActivateOverlayUrl(const char*) override {}

    void SetVibration(uint64_t, float, float, float, float) override {}
    void SetLEDColor(uint64_t, uint8_t, uint8_t, uint8_t) override {}

private:
    std::mutex m_nullMutex;
};
