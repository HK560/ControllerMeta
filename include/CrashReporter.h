#pragma once

#include <string>
#include <optional>
#include <cstdint>

namespace CrashReporter {

struct DiscoveryResult {
    int count{0};
    std::wstring newestPath;
};

// Returns a process exit code when command line requested helper mode.
// std::nullopt means normal application startup should continue.
std::optional<int> TryRunHandlerMode(int argc, wchar_t* argv[]);

bool Initialize(const std::wstring& appDataDir);
void Shutdown();

// Atomically marks pending sidecars as discovered and rotates old dumps.
DiscoveryResult ConsumePendingReports(const std::wstring& appDataDir);

} // namespace CrashReporter
