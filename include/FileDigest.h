#pragma once

#include <cstdint>
#include <string>

// 计算文件的 SHA-256 十六进制摘要（小写）。
// 打开文件时只允许共享读取，避免摘要计算期间被其他进程写入。
bool ComputeFileSha256(const std::wstring& path,
                       std::string& digestHex,
                       std::string& error);

// 校验字符串是否为 64 位小写/大写十六进制 SHA-256。
bool IsSha256HexDigest(const std::string& digest);

// 把 GitHub 的 "sha256:<hex>" 形式归一化为 64 位小写摘要；非法返回空串。
std::string NormalizeSha256Digest(const std::string& rawDigest);
