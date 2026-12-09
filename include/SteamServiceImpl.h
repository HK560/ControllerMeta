#pragma once
#ifdef CM_STEAM_BUILD
#include "ISteamService.h"
#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "steam_api.h"

class SteamServiceImpl final : public ISteamService {
public:
    bool RestartIfNecessary() override;
    bool Init()     override;
    void Shutdown() override;
    void Update()   override;
    bool IsAvailable() const override { return m_available; }
    bool IsSteamBuild() const override { return true; }
    uint64_t GetSteamId64() const override;
    bool EnsureSteamInputVdfInstalled() override;

    std::vector<SteamControllerInfo> GetControllers() const override;
    SteamControllerInfo FindByHandle(uint64_t handle) const override;
    SteamControllerInfo FindByVidPid(uint16_t vid, uint16_t pid) const override;

    SteamMotionData GetMotionData(uint64_t handle) const override;

    // 高频轮询支持
    std::unique_lock<std::mutex> LockMutex() override;
    void StartHighFrequencyPolling() override;
    void StopHighFrequencyPolling() override;
    SteamActionHandleSnapshot GetActionHandleSnapshot() const override;

    void InitInputActions() override;
    SteamInputState GetInputState(uint64_t handle) const override;

    void UnlockAchievement(const char* apiName) override;
    bool IsAchievementUnlocked(const char* apiName) const override;

    bool SaveSettingsToCloud(const std::string& json) override;
    bool LoadSettingsFromCloud(std::string& outJson) override;

    bool IsDlcOwned(uint32_t appId) const override;

    void ActivateOverlay(const char* dialog) override;
    void ActivateOverlayUrl(const char* url) override;

    void SetVibration(uint64_t handle,
                      float left,
                      float right,
                      float leftTrigger,
                      float rightTrigger) override;
    void SetLEDColor(uint64_t handle, uint8_t r, uint8_t g, uint8_t b) override;

    SteamServiceImpl()
        : m_callbackUserStatsReceived(this, &SteamServiceImpl::OnUserStatsReceived)
        , m_callbackUserStatsStored(this, &SteamServiceImpl::OnUserStatsStored) {}
    ~SteamServiceImpl() override { Shutdown(); }

private:
    void RefreshControllers();  // 调用前需持锁

    STEAM_CALLBACK(SteamServiceImpl, OnUserStatsReceived, UserStatsReceived_t, m_callbackUserStatsReceived);
    STEAM_CALLBACK(SteamServiceImpl, OnUserStatsStored, UserStatsStored_t, m_callbackUserStatsStored);

    bool m_available  = false;
    bool m_apiInited  = false;
    bool m_statsReady = false;

    // Steam Input Actions
    InputActionSetHandle_t m_actionSetGamepadDiag = 0;
    InputAnalogActionHandle_t m_ahMove = 0;
    InputAnalogActionHandle_t m_ahCamera = 0;
    InputAnalogActionHandle_t m_ahTriggerL = 0;
    InputAnalogActionHandle_t m_ahTriggerR = 0;

    struct DigitalBtn {
        InputDigitalActionHandle_t handle;
        uint32_t mask;
    };
    std::vector<DigitalBtn> m_digitalBtns;

    std::vector<std::string>         m_pendingAchievements;

    mutable std::mutex               m_mutex;
    std::vector<SteamControllerInfo> m_controllers;
    std::optional<uint16_t>          m_lastSessionConfig;
    std::vector<uint64_t>            m_loggedFilteredHandles;

    // 高频轮询状态标志
    std::atomic<bool>                m_pollerActive{ false };
};
#endif // CM_STEAM_BUILD
