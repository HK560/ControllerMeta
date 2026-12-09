#pragma once

#include <cstdint>
#include <string>

bool TryRunUpdateInstallerMode(int& exitCode);
bool LaunchUpdateInstaller(
    const std::wstring& verifiedSourcePath,
    const std::wstring& targetExecutablePath,
    const std::string& expectedSha256,
    uint64_t expectedSize,
    std::string& error);
