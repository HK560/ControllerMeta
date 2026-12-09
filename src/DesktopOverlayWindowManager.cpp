#include "DesktopOverlayWindowManager.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "DesktopOverlayWindow.h"
#include "OverlayServer.h"
#include "OverlayTemplateRegistry.h"
#include "Utils.h"

#include "rapidjson/document.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

using namespace rapidjson;

DesktopOverlayWindowManager::~DesktopOverlayWindowManager() = default;

void DesktopOverlayWindowManager::Initialize(HINSTANCE instance,
                                             const std::wstring& webViewUserDataRoot,
                                             OverlayServer* overlayServer) {
    m_instance = instance;
    m_webViewUserDataRoot = webViewUserDataRoot;
    m_overlayServer = overlayServer;
}

void DesktopOverlayWindowManager::RestoreFromSettings() {
    m_entries.clear();
    for (const auto& settings : SettingsManager::Get().GetDesktopOverlays()) {
        OverlayEntry entry;
        entry.settings = settings;
        const std::string sanitizedRoute = SanitizeOverlayRoute(entry.settings.templateId, entry.settings.route);
        if (!sanitizedRoute.empty()) {
            entry.settings.route = sanitizedRoute;
        }
        m_entries.push_back(std::move(entry));
    }

    for (auto& entry : m_entries) {
        EnsureWindowCreated(entry);
    }
}

std::string DesktopOverlayWindowManager::CreateOverlay(const std::string& templateId,
                                                       const std::optional<std::string>& route) {
    const OverlayTemplateInfo* templateInfo = FindOverlayTemplate(templateId);
    if (!templateInfo) {
        templateInfo = FindOverlayTemplate("sticks");
    }
    if (!templateInfo) {
        return {};
    }

    OverlayEntry entry;
    entry.settings.id = GenerateOverlayId();
    entry.settings.templateId = templateInfo->id;
    entry.settings.route = route.has_value()
        ? SanitizeOverlayRoute(templateInfo->id, *route)
        : std::string(templateInfo->route);
    int defaultWidth = templateInfo->defaultWidth;
    int defaultHeight = templateInfo->defaultHeight;
    ResolveOverlayDefaultDimensions(templateInfo->id, entry.settings.route, defaultWidth, defaultHeight);
    entry.settings.width = defaultWidth;
    entry.settings.height = defaultHeight;
    entry.settings.alwaysOnTop = true;

    const int offset = static_cast<int>(m_entries.size()) * 24;
    entry.settings.x = 100 + offset;
    entry.settings.y = 100 + offset;

    m_entries.push_back(std::move(entry));
    EnsureWindowCreated(m_entries.back());
    SyncSettings();
    return m_entries.back().settings.id;
}

bool DesktopOverlayWindowManager::UpdateOverlay(const std::string& id,
                                                const std::optional<std::string>& templateId,
                                                const std::optional<std::string>& route) {
    auto* entry = FindEntry(id);
    if (!entry) {
        return false;
    }

    if (entry->window) {
        const DesktopOverlaySettings snapshot = entry->window->Snapshot();
        entry->settings.x = snapshot.x;
        entry->settings.y = snapshot.y;
        entry->settings.width = snapshot.width;
        entry->settings.height = snapshot.height;
    }

    const std::string oldTemplateId = entry->settings.templateId;
    const std::string oldRoute = entry->settings.route;
    int oldDefaultWidth = entry->settings.width;
    int oldDefaultHeight = entry->settings.height;
    ResolveOverlayDefaultDimensions(oldTemplateId, oldRoute, oldDefaultWidth, oldDefaultHeight);

    const OverlayTemplateInfo* targetTemplate = templateId.has_value()
        ? FindOverlayTemplate(*templateId)
        : FindOverlayTemplate(entry->settings.templateId);
    if (!targetTemplate) {
        return false;
    }

    const bool templateChanged = templateId.has_value() && (*templateId != oldTemplateId);
    std::string nextRoute = entry->settings.route;
    if (route.has_value()) {
        nextRoute = SanitizeOverlayRoute(targetTemplate->id, *route);
    } else if (templateChanged) {
        nextRoute = targetTemplate->route;
    }
    const bool routeChanged = (nextRoute != oldRoute);

    entry->settings.templateId = targetTemplate->id;
    entry->settings.route = nextRoute;

    int newDefaultWidth = targetTemplate->defaultWidth;
    int newDefaultHeight = targetTemplate->defaultHeight;
    ResolveOverlayDefaultDimensions(targetTemplate->id, nextRoute, newDefaultWidth, newDefaultHeight);

    if (templateChanged) {
        entry->settings.width = newDefaultWidth;
        entry->settings.height = newDefaultHeight;
    } else if (newDefaultWidth != oldDefaultWidth || newDefaultHeight != oldDefaultHeight) {
        const float currentScale = (oldDefaultWidth > 0)
            ? std::clamp(static_cast<float>(entry->settings.width) / static_cast<float>(oldDefaultWidth), 0.1f, 2.0f)
            : 1.0f;
        entry->settings.width = std::max(32, static_cast<int>(std::lround(static_cast<double>(newDefaultWidth) * currentScale)));
        entry->settings.height = std::max(32, static_cast<int>(std::lround(static_cast<double>(newDefaultHeight) * currentScale)));
    }

    std::optional<std::wstring> newUrl;
    if (templateChanged || routeChanged) {
        ++entry->urlRevision;
        newUrl = BuildOverlayUrl(entry->settings.id, entry->settings.route, entry->urlRevision);
    }

    EnsureWindowCreated(*entry);
    if (entry->window) {
        if (newUrl.has_value()) {
            entry->window->UpdateSettings(entry->settings, &*newUrl);
        } else {
            entry->window->UpdateSettings(entry->settings);
        }
    }

    SyncSettings();
    return true;
}

bool DesktopOverlayWindowManager::DeleteOverlay(const std::string& id) {
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
        if (it->settings.id != id) {
            continue;
        }

        if (it->window) {
            auto window = std::move(it->window);
            window->Close();
        }

        m_entries.erase(it);
        if (m_entries.empty()) {
            m_editMode = false;
        }
        SyncSettings();
        return true;
    }

    return false;
}

bool DesktopOverlayWindowManager::ScaleOverlayByStep(const std::string& id, int direction) {
    auto* entry = FindEntry(id);
    if (!entry) {
        return false;
    }

    EnsureWindowCreated(*entry);
    return entry->window ? entry->window->ScaleByStep(direction) : false;
}

bool DesktopOverlayWindowManager::ApplyOverlayScale(const std::string& id, float scale) {
    auto* entry = FindEntry(id);
    if (!entry) {
        return false;
    }

    EnsureWindowCreated(*entry);
    return entry->window ? entry->window->ApplyScale(scale) : false;
}

void DesktopOverlayWindowManager::SetEditMode(bool editMode) {
    m_editMode = editMode && !m_entries.empty();
    for (auto& entry : m_entries) {
        if (entry.window) {
            entry.window->SetEditMode(m_editMode);
        }
    }
}

bool DesktopOverlayWindowManager::HasOverlays() const {
    return !m_entries.empty();
}

std::string DesktopOverlayWindowManager::BuildOverlayListJson(const char* messageType) const {
    Document doc;
    doc.SetObject();
    auto& a = doc.GetAllocator();
    doc.AddMember("type", Value(messageType, a), a);

    Value items(kArrayType);
    for (const auto& entry : m_entries) {
        DesktopOverlaySettings snapshot = entry.settings;
        if (entry.window) {
            snapshot = entry.window->Snapshot();
            snapshot.templateId = entry.settings.templateId;
            snapshot.route = entry.settings.route;
            snapshot.alwaysOnTop = entry.settings.alwaysOnTop;
        }

        Value item(kObjectType);
        item.AddMember("id", Value(snapshot.id.c_str(), a), a);
        item.AddMember("templateId", Value(snapshot.templateId.c_str(), a), a);
        item.AddMember("route", Value(snapshot.route.c_str(), a), a);
        item.AddMember("x", snapshot.x, a);
        item.AddMember("y", snapshot.y, a);
        item.AddMember("width", snapshot.width, a);
        item.AddMember("height", snapshot.height, a);
        item.AddMember("alwaysOnTop", snapshot.alwaysOnTop, a);
        items.PushBack(item, a);
    }

    doc.AddMember("items", items, a);
    doc.AddMember("editMode", m_editMode, a);

    StringBuffer buffer;
    Writer<StringBuffer> writer(buffer);
    doc.Accept(writer);
    return buffer.GetString();
}

void DesktopOverlayWindowManager::Shutdown() {
    for (auto& entry : m_entries) {
        if (!entry.window) {
            continue;
        }

        auto window = std::move(entry.window);
        window->Close();
    }
}

void DesktopOverlayWindowManager::HandleWindowSettingsChanged(const DesktopOverlaySettings& settings) {
    auto* entry = FindEntry(settings.id);
    if (!entry) {
        return;
    }

    entry->settings = settings;
    SyncSettings();
}

DesktopOverlayWindowManager::OverlayEntry* DesktopOverlayWindowManager::FindEntry(const std::string& id) {
    for (auto& entry : m_entries) {
        if (entry.settings.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

const DesktopOverlayWindowManager::OverlayEntry* DesktopOverlayWindowManager::FindEntry(const std::string& id) const {
    for (const auto& entry : m_entries) {
        if (entry.settings.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

bool DesktopOverlayWindowManager::EnsureOverlayServerRunning() {
    if (!m_overlayServer) {
        return false;
    }
    if (m_overlayServer->IsRunning()) {
        return true;
    }

    const int actualPort = m_overlayServer->Start(SettingsManager::Get().overlayPort);
    if (actualPort <= 0) {
        return false;
    }

    SettingsManager::Get().overlayPort = actualPort;
    SettingsManager::Get().SaveToFile();
    return true;
}

std::wstring DesktopOverlayWindowManager::BuildOverlayUrl(const std::string& id,
                                                          const std::string& route,
                                                          unsigned int revision) const {
    const int port = (m_overlayServer && m_overlayServer->IsRunning())
        ? m_overlayServer->GetPort()
        : SettingsManager::Get().overlayPort;

    return L"http://localhost:" + std::to_wstring(port) +
           L"/?desktop-overlay=1&overlay-id=" + Utf8ToWide(id) +
           (m_editMode ? L"&edit-mode=1" : L"") +
           (revision > 0 ? L"&rev=" + std::to_wstring(revision) : L"") +
           Utf8ToWide(route);
}

std::wstring DesktopOverlayWindowManager::BuildUserDataDir(const std::string& id) const {
    return (std::filesystem::path(m_webViewUserDataRoot) / L"DesktopOverlays" / Utf8ToWide(id)).wstring();
}

void DesktopOverlayWindowManager::SyncSettings() {
    std::vector<DesktopOverlaySettings> overlays;
    overlays.reserve(m_entries.size());
    for (const auto& entry : m_entries) {
        DesktopOverlaySettings snapshot = entry.settings;
        if (entry.window) {
            snapshot = entry.window->Snapshot();
            snapshot.templateId = entry.settings.templateId;
            snapshot.route = entry.settings.route;
            snapshot.alwaysOnTop = entry.settings.alwaysOnTop;
        }
        overlays.push_back(std::move(snapshot));
    }

    SettingsManager::Get().SetDesktopOverlays(std::move(overlays));
}

void DesktopOverlayWindowManager::EnsureWindowCreated(OverlayEntry& entry) {
    if (entry.window) {
        return;
    }
    if (!EnsureOverlayServerRunning()) {
        return;
    }

    auto window = std::make_unique<DesktopOverlayWindow>();
    const std::wstring url = BuildOverlayUrl(entry.settings.id, entry.settings.route, entry.urlRevision);
    if (!window->Create(
            m_instance,
            BuildUserDataDir(entry.settings.id),
            entry.settings,
            url,
            this,
            m_editMode)) {
        return;
    }

    entry.window = std::move(window);
}

std::string DesktopOverlayWindowManager::GenerateOverlayId() {
    unsigned int ordinal = m_nextOverlayOrdinal;
    while (true) {
        const std::string candidate = "desktop_overlay_" + std::to_string(ordinal);
        if (!FindEntry(candidate)) {
            m_nextOverlayOrdinal = ordinal + 1;
            return candidate;
        }
        ++ordinal;
    }
}
