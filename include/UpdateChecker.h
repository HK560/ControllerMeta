#pragma once

#include <cstdint>
#include <functional>
#include <string>

struct UpdateInfo {
    std::string latestVersion;
    std::string releaseUrl;
    std::string releaseNotes;
    std::string publishedAt;
    std::string downloadUrl;
    std::string downloadDigest;
    uint64_t downloadSize = 0;

    bool CanAutoUpdate() const {
        return !downloadUrl.empty() && downloadDigest.size() == 64 && downloadSize > 0;
    }
};

struct UpdateCheckResult {
    bool hasUpdate;
    UpdateInfo info;
    std::string error;
};

using UpdateCallback = std::function<void(bool hasUpdate, UpdateInfo info, std::string error)>;

void CheckUpdateAsync(const std::string& currentVersion, UpdateCallback callback);
void TriggerUpdateCheck();
void SetUpdateCheckInProgress(bool inProgress);
void PostUpdateResult(
    const std::string& status,
    const UpdateInfo& info = {},
    const std::string& error = "");

void StartDownloadUpdateAsync(bool useMirror);
void CancelDownloadUpdate();
void ApplyUpdateAndRestart();

void PostJsonSafe(const std::string& json);
void PostUpdateDownloadProgress(uint64_t downloaded, uint64_t total, int percentage);
void PostUpdateDownloadComplete();
void PostUpdateDownloadCancelled();
void PostUpdateDownloadError(const std::string& error);
