#pragma once
#include <string>
#include <windows.h>

// 获取当前 EXE 所在目录
std::wstring GetExeDirectory();

// 提取 URL 的 origin（scheme://host[:port]）；格式非法时返回空串。
std::wstring ExtractUrlOrigin(const std::wstring& url);

// 判断两个 URL 是否同源；允许 localhost 与 127.0.0.1 视为同一主机。
bool IsSameOriginAllowingLoopback(const std::wstring& left, const std::wstring& right);

// 大小写不敏感的前缀判断（仅比较 ASCII 字母）。
bool StartsWithCaseInsensitive(const std::wstring& value, const std::wstring& prefix);

// 外部链接只允许 http/https，且拒绝控制字符与超长 URL。
bool IsAllowedExternalUrl(const std::wstring& url);

// 在系统默认浏览器中打开已通过 IsAllowedExternalUrl 校验的链接。
bool OpenExternalUrl(const std::wstring& url);

// 确保目录存在并在 Windows 资源管理器中打开该目录。
bool OpenDirectoryInExplorer(const std::wstring& dirPath);

// UTF-8 字符串转宽字符串 (UTF-16)
std::wstring Utf8ToWide(const std::string& s);

// 确保目录存在：已存在的目录（即使当前令牌没有写权限）视为成功。
// 返回 false 时 errorCode 为 Win32 错误码，可直接交给 FormatMessageW。
bool EnsureDirectoryExists(const std::wstring& path, DWORD& errorCode) noexcept;

// 从 RCDATA 资源中提取文件到指定路径；若 expectedSize 与现有文件一致则跳过重写。
bool EnsureResourceFile(int resourceId, const std::wstring& filename, unsigned int expectedSize = 0);

// 将嵌入式前端资源释放到指定目录（Release only）。
bool EnsureEmbeddedFrontendAssets(const std::wstring& rootDir);

// Remove extracted frontend versions that are no longer in use.
void CleanupStaleFrontendAssets(const std::wstring& frontendRoot,
                               const std::wstring& currentDir);

// 设置 WinMM 高精度定时器 (1ms)
void SetHighResTimer(bool enable);
