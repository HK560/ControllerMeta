#pragma once
#define NOMINMAX
#include <Windows.h>
#include <string>
#include <cstdint>
#include <map>
#include <vector>
#include <mutex>
#include "DeviceFilter.h"

// 陀螺仪零偏数据结构
struct GyroBiasData {
    float biasX = 0.0f;
    float biasY = 0.0f;
    float biasZ = 0.0f;
    uint64_t timestamp = 0;  // 校准时间戳（Unix时间戳，秒）
};

struct DesktopOverlaySettings {
    std::string id;
    std::string templateId;
    std::string route;
    int x = 100;
    int y = 100;
    int width = 720;
    int height = 420;
    bool alwaysOnTop = true;
};

struct MainWindowPlacementSettings {
    bool valid = false;
    int x = 0;
    int y = 0;
    int width = 1330;
    int height = 890;
    bool maximized = false;
};

// 集中式应用配置管理，支持 AppData 持久化与 JSON 读写
class SettingsManager {
public:
    static SettingsManager& Get();

    void SetAppDataDir(std::wstring appDataDir);
    std::wstring GetAppDataDir() const;

    void LoadFromFile();
    void SaveToFile();

    // 运行时配置
    bool autoCheckUpdate      = true;
    bool backgroundPushEnabled = false;
    bool minimizeToTrayEnabled = false;
    int  overlayPort          = 24560;
    uint32_t gameInputIntervalUs = 100; // 默认 0.1ms，供扩展输入轮询线程复用
    int  latencyAlgorithm    = 0;   // 0: Legacy, 1: Decent
    bool unifiedDeviceRecognitionEnabled = true;
    bool steamInputVdfInstalled = false;
    uint32_t steamInputVdfInstalledAppId = 0;
    uint32_t steamInputVdfInstalledAccountId = 0;
    std::string steamInputVdfInstallSignature;
    MainWindowPlacementSettings mainWindowPlacement;
    std::string appTheme = "dark";
    bool IsDarkTheme() const { return appTheme != "light"; }

    // 前端透传配置（不透明 JSON 字符串，由 save_settings / load_settings IPC 独立维护）
    void SaveFrontendSettings(const std::string& jsonUtf8);
    std::string LoadFrontendSettings();

    // 陀螺仪零偏管理（按设备 ID 存储）
    void SaveGyroBias(const std::string& deviceId, const GyroBiasData& bias);
    GyroBiasData LoadGyroBias(const std::string& deviceId);
    void ClearGyroBias(const std::string& deviceId);
    const std::vector<DesktopOverlaySettings>& GetDesktopOverlays() const { return m_desktopOverlays; }
    void SetDesktopOverlays(std::vector<DesktopOverlaySettings> overlays);

    // 设备屏蔽过滤规则管理
    std::vector<DeviceFilterRule> GetDeviceFilterRules() const;
    void SetDeviceFilterRules(std::vector<DeviceFilterRule> rules);

private:
    SettingsManager() = default;
    std::wstring GetSettingsPath() const;

    // 陀螺仪零偏存储（设备ID -> 零偏数据）
    mutable std::mutex m_gyroBiasMutex;
    std::map<std::string, GyroBiasData> m_gyroBiasMap;
    mutable std::mutex m_deviceFilterMutex;
    std::vector<DeviceFilterRule> m_deviceFilterRules;
    std::vector<DesktopOverlaySettings> m_desktopOverlays;
    std::string m_frontendSettingsMirrorJson;
    bool m_frontendSettingsNeedsRewrite = false;
    std::wstring m_appDataDirOverride;
};
