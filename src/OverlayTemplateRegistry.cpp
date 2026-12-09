#include "OverlayTemplateRegistry.h"

#include <algorithm>
#include <cctype>

namespace {
constexpr size_t kMaxOverlayQueryLength = 512;

const std::vector<OverlayTemplateInfo> kOverlayTemplates = {
    { "gamepad", "#gamepad-overlay", 960, 540 },
    { "sticks", "#overlay", 720, 420 },
    { "stick-wave", "#stick-wave-overlay", 640, 240 },
    { "stick-step", "#stick-step-overlay", 320, 184 },
    { "motion", "#motion-overlay", 520, 520 },
    { "stats", "#stats-overlay", 560, 320 },
    { "gyro", "#gyro-overlay", 360, 480 },
    { "buttons", "#button-overlay", 640, 180 },
};

bool IsSafeQueryChar(unsigned char ch) {
    if (ch <= 0x20 || ch >= 0x7F) {
        return false;
    }
    switch (ch) {
    case '#':
    case '<':
    case '>':
    case '"':
    case '\'':
    case '\\':
        return false;
    default:
        return true;
    }
}

std::string_view ExtractHashQuery(std::string_view route) {
    const size_t qPos = route.find('?');
    if (qPos == std::string_view::npos || qPos + 1 >= route.size()) {
        return {};
    }
    return route.substr(qPos + 1);
}

bool HasQueryFlag(std::string_view query, std::string_view flag) {
    size_t start = 0;
    while (start <= query.size()) {
        size_t amp = query.find('&', start);
        if (amp == std::string_view::npos) {
            amp = query.size();
        }
        std::string_view token = query.substr(start, amp - start);
        size_t eq = token.find('=');
        std::string_view key = (eq == std::string_view::npos) ? token : token.substr(0, eq);

        if (key.size() == flag.size()) {
            bool match = true;
            for (size_t i = 0; i < key.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(key[i])) !=
                    std::tolower(static_cast<unsigned char>(flag[i]))) {
                    match = false;
                    break;
                }
            }
            if (match) {
                return true;
            }
        }

        if (amp == query.size()) {
            break;
        }
        start = amp + 1;
    }
    return false;
}
}

const OverlayTemplateInfo* FindOverlayTemplate(std::string_view id) {
    for (const auto& item : kOverlayTemplates) {
        if (id == item.id) {
            return &item;
        }
    }
    return nullptr;
}

const std::vector<OverlayTemplateInfo>& GetOverlayTemplates() {
    return kOverlayTemplates;
}

std::string SanitizeOverlayRoute(std::string_view templateId, std::string_view requestedRoute) {
    const OverlayTemplateInfo* templateInfo = FindOverlayTemplate(templateId);
    if (!templateInfo) {
        return {};
    }

    const std::string_view baseRoute(templateInfo->route);
    if (requestedRoute.empty() || requestedRoute == baseRoute) {
        return std::string(baseRoute);
    }

    if (requestedRoute.size() <= baseRoute.size() + 1 ||
        requestedRoute.substr(0, baseRoute.size()) != baseRoute ||
        requestedRoute[baseRoute.size()] != '?') {
        return std::string(baseRoute);
    }

    const std::string_view query = requestedRoute.substr(baseRoute.size() + 1);
    if (query.empty() || query.size() > kMaxOverlayQueryLength) {
        return std::string(baseRoute);
    }

    for (char ch : query) {
        if (!IsSafeQueryChar(static_cast<unsigned char>(ch))) {
            return std::string(baseRoute);
        }
    }

    return std::string(requestedRoute);
}

bool ResolveOverlayDefaultDimensions(std::string_view templateId,
                                     std::string_view route,
                                     int& outWidth,
                                     int& outHeight) {
    const OverlayTemplateInfo* templateInfo = FindOverlayTemplate(templateId);
    if (!templateInfo) {
        return false;
    }

    outWidth = templateInfo->defaultWidth;
    outHeight = templateInfo->defaultHeight;

    const std::string_view query = ExtractHashQuery(route);
    if (query.empty()) {
        return true;
    }

    if (templateId == "sticks") {
        const bool hasL = HasQueryFlag(query, "l");
        const bool hasR = HasQueryFlag(query, "r");
        if (hasL != hasR) {
            outWidth = templateInfo->defaultHeight;
            outHeight = templateInfo->defaultHeight;
        }
    } else if (templateId == "gyro") {
        if (HasQueryFlag(query, "s")) {
            outHeight = 120;
        }
    }

    return true;
}
