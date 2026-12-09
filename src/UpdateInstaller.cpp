#include "UpdateInstaller.h"

#include <windows.h>
#include <shellapi.h>

#include "FileDigest.h"
#include "Utils.h"

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr int kMaxMoveAttempts = 50;
constexpr DWORD kMoveRetryDelayMs = 100;
constexpr DWORD kParentWaitTimeoutMs = 120000;

struct InstallerParameters {
    DWORD waitPid = 0;
    std::wstring sourcePath;
    std::wstring targetPath;
    std::wstring helperPath;
    std::string expectedDigest;
    uint64_t expectedSize = 0;
};

std::wstring QuoteCommandLineArgument(const std::wstring& argument) {
    if (argument.empty()) {
        return L"\"\"";
    }

    if (argument.find_first_of(L" \t\"") == std::wstring::npos) {
        return argument;
    }

    std::wstring quoted = L"\"";
    size_t backslashCount = 0;
    for (const wchar_t ch : argument) {
        if (ch == L'\\') {
            ++backslashCount;
            continue;
        }

        if (ch == L'\"') {
            quoted.append(backslashCount * 2 + 1, L'\\');
            quoted.push_back(L'\"');
            backslashCount = 0;
            continue;
        }

        quoted.append(backslashCount, L'\\');
        backslashCount = 0;
        quoted.push_back(ch);
    }

    quoted.append(backslashCount * 2, L'\\');
    quoted.push_back(L'\"');
    return quoted;
}

bool ParseUint32(const std::wstring& value, DWORD& result) {
    try {
        const unsigned long parsed = std::stoul(value);
        if (parsed == 0 || parsed > MAXDWORD) {
            return false;
        }
        result = static_cast<DWORD>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

bool ParseUint64(const std::wstring& value, uint64_t& result) {
    try {
        const unsigned long long parsed = std::stoull(value);
        if (parsed == 0) {
            return false;
        }
        result = static_cast<uint64_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

std::string ToAscii(const std::wstring& value) {
    std::string result;
    result.reserve(value.size());
    for (const wchar_t ch : value) {
        if (ch > 0x7f) {
            return {};
        }
        result.push_back(static_cast<char>(ch));
    }
    return result;
}

bool ParseInstallerParameters(InstallerParameters& parameters) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return false;
    }

    bool installerMode = false;
    for (int index = 1; index < argc; ++index) {
        const std::wstring argument = argv[index];
        if (argument == L"--apply-update") {
            installerMode = true;
        } else if (argument == L"--wait-pid" && index + 1 < argc) {
            ParseUint32(argv[++index], parameters.waitPid);
        } else if (argument == L"--update-source" && index + 1 < argc) {
            parameters.sourcePath = argv[++index];
        } else if (argument == L"--update-target" && index + 1 < argc) {
            parameters.targetPath = argv[++index];
        } else if (argument == L"--update-helper" && index + 1 < argc) {
            parameters.helperPath = argv[++index];
        } else if (argument == L"--update-digest" && index + 1 < argc) {
            parameters.expectedDigest = ToAscii(argv[++index]);
        } else if (argument == L"--update-size" && index + 1 < argc) {
            ParseUint64(argv[++index], parameters.expectedSize);
        }
    }

    LocalFree(argv);
    return installerMode;
}

bool LaunchExecutable(const std::wstring& executablePath) {
    std::wstring commandLine = QuoteCommandLineArgument(executablePath);
    STARTUPINFOW startupInfo{};
    startupInfo.cb = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo{};
    const BOOL created = CreateProcessW(
        executablePath.c_str(),
        commandLine.data(),
        nullptr,
        nullptr,
        FALSE,
        0,
        nullptr,
        nullptr,
        &startupInfo,
        &processInfo);
    if (!created) {
        return false;
    }

    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);
    return true;
}

std::wstring GetCurrentExecutablePath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    while (buffer.size() <= 32768) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
            static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size() - 1) return std::wstring(buffer.data(), length);
        buffer.resize(buffer.size() * 2);
    }
    return {};
}

std::wstring NormalizePathForComparison(const std::wstring& path) {
    std::error_code ec;
    std::wstring normalized = std::filesystem::path(path).lexically_normal().native();
    std::replace(normalized.begin(), normalized.end(), L'/', L'\\');
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return normalized;
}

bool HasReparsePoint(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

std::wstring CreateUniqueHelperPath() {
    wchar_t tempDirectory[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, tempDirectory) == 0) {
        return {};
    }

    wchar_t tempPath[MAX_PATH]{};
    if (GetTempFileNameW(tempDirectory, L"CMU", 0, tempPath) == 0) {
        return {};
    }

    DeleteFileW(tempPath);
    std::wstring helperPath = tempPath;
    helperPath += L".exe";
    return helperPath;
}

std::wstring CreateStagedUpdatePath(const std::wstring& targetExecutablePath) {
    return targetExecutablePath + L".update-" + std::to_wstring(GetCurrentProcessId()) +
        L"-" + std::to_wstring(GetTickCount64()) + L".tmp";
}

std::wstring CreateBackupPath(const std::wstring& targetExecutablePath) {
    return targetExecutablePath + L".backup-" + std::to_wstring(GetCurrentProcessId()) +
        L"-" + std::to_wstring(GetTickCount64()) + L".tmp";
}

void WriteInstallerDiagnostic(const std::string& message, DWORD errorCode = ERROR_SUCCESS) {
    wchar_t tempDirectory[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, tempDirectory) == 0) {
        return;
    }

    const std::wstring logPath = std::wstring(tempDirectory) + L"ControllerMeta_updater.log";
    HANDLE logFile = CreateFileW(logPath.c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (logFile == INVALID_HANDLE_VALUE) {
        return;
    }

    std::string line = message;
    if (errorCode != ERROR_SUCCESS) {
        line += " (error=" + std::to_string(errorCode) + ")";
    }
    line += "\r\n";
    DWORD bytesWritten = 0;
    WriteFile(logFile, line.data(), static_cast<DWORD>(line.size()), &bytesWritten, nullptr);
    CloseHandle(logFile);
}

// 校验更新包的路径关系、字节大小与 SHA-256。
// 只接受本进程自身作为 helper，且源文件必须是与目标同目录的暂存副本，
// 防止命令行参数被伪造后用于替换或删除任意文件。
bool ValidateUpdatePackage(const InstallerParameters& parameters,
                           bool verifyDigest,
                           std::string& error) {
    if (parameters.waitPid == 0 || parameters.sourcePath.empty() ||
        parameters.targetPath.empty() || parameters.helperPath.empty()) {
        error = "Invalid updater helper arguments";
        return false;
    }
    if (!IsSha256HexDigest(parameters.expectedDigest) || parameters.expectedSize == 0) {
        error = "Missing update digests";
        return false;
    }

    const std::filesystem::path source(parameters.sourcePath);
    const std::filesystem::path target(parameters.targetPath);
    const std::filesystem::path helper(parameters.helperPath);

    if (!source.is_absolute() || !target.is_absolute() || !helper.is_absolute()) {
        error = "Updater paths must be absolute";
        return false;
    }

    if (NormalizePathForComparison(helper.native()) !=
        NormalizePathForComparison(GetCurrentExecutablePath())) {
        error = "Updater helper path does not match the running executable";
        return false;
    }

    if (target.extension().wstring() != L".exe") {
        error = "Update target must be an executable";
        return false;
    }

    if (NormalizePathForComparison(source.parent_path().native()) !=
        NormalizePathForComparison(target.parent_path().native())) {
        error = "Update source must be staged beside the target";
        return false;
    }

    const std::wstring expectedPrefix = target.filename().native() + L".update-";
    if (!StartsWithCaseInsensitive(source.filename().native(), expectedPrefix)) {
        error = "Update source name does not match the staged naming scheme";
        return false;
    }

    if (HasReparsePoint(source.wstring()) || HasReparsePoint(target.wstring()) ||
        HasReparsePoint(helper.wstring())) {
        error = "Updater refuses to operate on reparse points";
        return false;
    }

    std::error_code sizeError;
    const auto actualSize = std::filesystem::file_size(source, sizeError);
    if (sizeError || static_cast<uint64_t>(actualSize) != parameters.expectedSize) {
        error = "Update package size is invalid";
        return false;
    }

    if (verifyDigest) {
        std::string actualDigest;
        std::string hashError;
        if (!ComputeFileSha256(source.wstring(), actualDigest, hashError)) {
            error = hashError;
            return false;
        }
        if (actualDigest != parameters.expectedDigest) {
            error = "Update package SHA-256 does not match the verified download";
            return false;
        }
    }

    return true;
}

// 安装失败时恢复旧版本并回到正常运行状态。
void AbortAndRelaunch(const InstallerParameters& parameters,
                      const std::wstring& backupPath,
                      const std::string& reason,
                      DWORD errorCode = ERROR_SUCCESS) {
    WriteInstallerDiagnostic(reason, errorCode);
    if (!backupPath.empty()) {
        MoveFileExW(backupPath.c_str(), parameters.targetPath.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
    DeleteFileW(parameters.sourcePath.c_str());
    LaunchExecutable(parameters.targetPath);
    MoveFileExW(parameters.helperPath.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}

bool IsSafeRelaunchTarget(const std::wstring& targetPath) {
    if (targetPath.empty()) {
        return false;
    }

    const std::filesystem::path target(targetPath);
    if (!target.is_absolute() || target.extension().wstring() != L".exe") {
        return false;
    }
    if (HasReparsePoint(targetPath)) {
        return false;
    }

    std::error_code ec;
    return std::filesystem::is_regular_file(target, ec) && !ec;
}

int RunUpdateInstallerMode(const InstallerParameters& parameters) {
    std::string validationError;
    if (!ValidateUpdatePackage(parameters, true, validationError)) {
        WriteInstallerDiagnostic(validationError);
        // 参数校验失败时避免把用户停在“应用已退出但未重启”的状态；
        // 目标路径仍按绝对路径 + .exe + 非重解析点校验，不使用命令解释器。
        if (IsSafeRelaunchTarget(parameters.targetPath)) {
            LaunchExecutable(parameters.targetPath);
        }
        return 2;
    }

    HANDLE parentProcess = OpenProcess(SYNCHRONIZE, FALSE, parameters.waitPid);
    if (parentProcess) {
        const DWORD waitResult = WaitForSingleObject(parentProcess, kParentWaitTimeoutMs);
        CloseHandle(parentProcess);
        if (waitResult != WAIT_OBJECT_0) {
            AbortAndRelaunch(parameters, {}, "Timed out waiting for the old process", waitResult);
            return 3;
        }
    } else {
        const DWORD error = GetLastError();
        if (error != ERROR_INVALID_PARAMETER) {
            AbortAndRelaunch(parameters, {}, "Failed to open the old process", error);
            return 4;
        }
    }

    // 等待期间文件仍可能被替换，替换前再校验一次。
    if (!ValidateUpdatePackage(parameters, true, validationError)) {
        AbortAndRelaunch(parameters, {}, validationError);
        return 6;
    }

    const std::wstring backupPath = CreateBackupPath(parameters.targetPath);
    if (!CopyFileW(parameters.targetPath.c_str(), backupPath.c_str(), FALSE)) {
        AbortAndRelaunch(parameters, {}, "Failed to back up the current executable",
            GetLastError());
        return 7;
    }

    bool replaced = false;
    DWORD replaceError = ERROR_SUCCESS;
    for (int attempt = 0; attempt < kMaxMoveAttempts; ++attempt) {
        if (MoveFileExW(
                parameters.sourcePath.c_str(),
                parameters.targetPath.c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            replaced = true;
            break;
        }

        const DWORD error = GetLastError();
        replaceError = error;
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED &&
            error != ERROR_LOCK_VIOLATION) {
            break;
        }
        Sleep(kMoveRetryDelayMs);
    }

    if (!replaced) {
        AbortAndRelaunch(parameters, backupPath, "Failed to replace the target executable",
            replaceError);
        return 5;
    }

    // 替换后再校验磁盘上的目标文件，防止替换窗口内被并发改写。
    std::string hashError;
    std::string installedDigest;
    std::error_code sizeError;
    const auto installedSize = std::filesystem::file_size(parameters.targetPath, sizeError);
    if (!ComputeFileSha256(parameters.targetPath, installedDigest, hashError) ||
        installedDigest != parameters.expectedDigest ||
        sizeError || static_cast<uint64_t>(installedSize) != parameters.expectedSize) {
        AbortAndRelaunch(parameters, backupPath,
            "Installed executable failed post-replacement verification");
        return 8;
    }

    DeleteFileW(backupPath.c_str());
    WriteInstallerDiagnostic("Replaced the target executable successfully");

    const bool launched = LaunchExecutable(parameters.targetPath);
    if (!launched) {
        WriteInstallerDiagnostic("Failed to launch the target executable", GetLastError());
    }
    MoveFileExW(parameters.helperPath.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return launched ? 0 : 5;
}

bool VerifyPackageFile(const std::wstring& path,
                       const std::string& expectedDigest,
                       uint64_t expectedSize,
                       std::string& error) {
    std::error_code sizeError;
    const auto actualSize = std::filesystem::file_size(path, sizeError);
    if (sizeError || static_cast<uint64_t>(actualSize) != expectedSize) {
        error = "Staged update size does not match the verified download";
        return false;
    }

    std::string actualDigest;
    if (!ComputeFileSha256(path, actualDigest, error)) {
        return false;
    }
    if (actualDigest != expectedDigest) {
        error = "Staged update SHA-256 does not match the verified download";
        return false;
    }
    return true;
}

} // namespace

bool TryRunUpdateInstallerMode(int& exitCode) {
    InstallerParameters parameters;
    if (!ParseInstallerParameters(parameters)) {
        return false;
    }

    exitCode = RunUpdateInstallerMode(parameters);
    return true;
}

bool LaunchUpdateInstaller(
    const std::wstring& verifiedSourcePath,
    const std::wstring& targetExecutablePath,
    const std::string& expectedSha256,
    uint64_t expectedSize,
    std::string& error) {
    if (!IsSha256HexDigest(expectedSha256) || expectedSize == 0) {
        error = "Refusing to install an update without a verified digest";
        return false;
    }

    const std::wstring stagedUpdatePath = CreateStagedUpdatePath(targetExecutablePath);
    if (!CopyFileW(verifiedSourcePath.c_str(), stagedUpdatePath.c_str(), TRUE)) {
        error = "Failed to stage the verified update beside the target executable";
        WriteInstallerDiagnostic(error, GetLastError());
        return false;
    }

    // 复制完成后再次校验，覆盖复制过程中的损坏或替换。
    if (!VerifyPackageFile(stagedUpdatePath, expectedSha256, expectedSize, error)) {
        DeleteFileW(stagedUpdatePath.c_str());
        WriteInstallerDiagnostic(error);
        return false;
    }

    const std::wstring helperPath = CreateUniqueHelperPath();
    if (helperPath.empty()) {
        DeleteFileW(stagedUpdatePath.c_str());
        error = "Failed to create updater helper path";
        WriteInstallerDiagnostic(error, GetLastError());
        return false;
    }

    if (!CopyFileW(targetExecutablePath.c_str(), helperPath.c_str(), TRUE)) {
        const DWORD copyError = GetLastError();
        DeleteFileW(stagedUpdatePath.c_str());
        DeleteFileW(helperPath.c_str());
        error = "Failed to copy updater helper";
        WriteInstallerDiagnostic(error, copyError);
        return false;
    }

    std::wstring commandLine = QuoteCommandLineArgument(helperPath) +
        L" --apply-update --wait-pid " + std::to_wstring(GetCurrentProcessId()) +
        L" --update-source " + QuoteCommandLineArgument(stagedUpdatePath) +
        L" --update-target " + QuoteCommandLineArgument(targetExecutablePath) +
        L" --update-helper " + QuoteCommandLineArgument(helperPath) +
        L" --update-digest " + Utf8ToWide(expectedSha256) +
        L" --update-size " + std::to_wstring(expectedSize);

    STARTUPINFOW startupInfo{};
    startupInfo.cb = sizeof(startupInfo);
    PROCESS_INFORMATION processInfo{};
    const BOOL created = CreateProcessW(
        helperPath.c_str(),
        commandLine.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &startupInfo,
        &processInfo);
    if (!created) {
        const DWORD launchError = GetLastError();
        DeleteFileW(stagedUpdatePath.c_str());
        DeleteFileW(helperPath.c_str());
        error = "Failed to launch updater helper";
        WriteInstallerDiagnostic(error, launchError);
        return false;
    }

    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);
    DeleteFileW(verifiedSourcePath.c_str());
    WriteInstallerDiagnostic("Updater helper launched with a same-volume staged package");
    return true;
}
