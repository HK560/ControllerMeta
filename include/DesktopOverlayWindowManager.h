#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "DesktopOverlayWindow.h"
#include "SettingsManager.h"

class OverlayServer;

class DesktopOverlayWindowManager {
public:
    ~DesktopOverlayWindowManager();

    void Initialize(HINSTANCE instance,
                    const std::wstring& webViewUserDataRoot,
                    OverlayServer* overlayServer);
    void RestoreFromSettings();
    std::string CreateOverlay(const std::string& templateId,
                              const std::optional<std::string>& route = std::nullopt);
    bool UpdateOverlay(const std::string& id,
                       const std::optional<std::string>& templateId = std::nullopt,
                       const std::optional<std::string>& route = std::nullopt);
    bool DeleteOverlay(const std::string& id);
    bool ScaleOverlayByStep(const std::string& id, int direction);
    bool ApplyOverlayScale(const std::string& id, float scale);
    void SetEditMode(bool editMode);
    bool IsEditMode() const { return m_editMode; }
    bool HasOverlays() const;
    std::string BuildOverlayListJson(const char* messageType = "desktop_overlay_list") const;
    void Shutdown();

    void HandleWindowSettingsChanged(const DesktopOverlaySettings& settings);

private:
    struct OverlayEntry {
        DesktopOverlaySettings settings;
        std::unique_ptr<DesktopOverlayWindow> window;
        unsigned int urlRevision = 0;
    };

    OverlayEntry* FindEntry(const std::string& id);
    const OverlayEntry* FindEntry(const std::string& id) const;
    bool EnsureOverlayServerRunning();
    std::wstring BuildOverlayUrl(const std::string& id,
                                 const std::string& route,
                                 unsigned int revision = 0) const;
    std::wstring BuildUserDataDir(const std::string& id) const;
    void SyncSettings();
    void EnsureWindowCreated(OverlayEntry& entry);
    std::string GenerateOverlayId();

    HINSTANCE m_instance = nullptr;
    std::wstring m_webViewUserDataRoot;
    OverlayServer* m_overlayServer = nullptr;
    std::vector<OverlayEntry> m_entries;
    unsigned int m_nextOverlayOrdinal = 1;
    bool m_editMode = false;
};
