#pragma once

#include <string>
#include <string_view>
#include <vector>

struct OverlayTemplateInfo {
    const char* id;
    const char* route;
    int defaultWidth;
    int defaultHeight;
};

const OverlayTemplateInfo* FindOverlayTemplate(std::string_view id);
const std::vector<OverlayTemplateInfo>& GetOverlayTemplates();

// 校验并规范化覆盖层路由（允许基础 hash 后附带安全查询参数，非法输入回退至模板默认路由）。
std::string SanitizeOverlayRoute(std::string_view templateId, std::string_view requestedRoute);

// 解析模板在特定路由参数下的默认基准尺寸（如单摇杆 420x420、陀螺仪仅状态栏 360x120）。
bool ResolveOverlayDefaultDimensions(std::string_view templateId,
                                     std::string_view route,
                                     int& outWidth,
                                     int& outHeight);
