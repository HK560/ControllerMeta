#include "Utils.h"
#include <filesystem>
#include <fstream>
#include <iostream>

// Utils.cpp 引用该全局变量，测试中提供定义
bool g_highResTimerActive = false;

namespace {

int g_failures = 0;

void ExpectDirectory(const std::wstring& path, const char* description) {
    DWORD error = ERROR_SUCCESS;
    if (!EnsureDirectoryExists(path, error)) {
        std::cerr << "FAILED: " << description << " (error=" << error << ")\n";
        ++g_failures;
    }
}

void ExpectDirectoryError(const std::wstring& path, DWORD expected, const char* description) {
    DWORD error = ERROR_SUCCESS;
    if (EnsureDirectoryExists(path, error) || error != expected) {
        std::cerr << "FAILED: " << description << " (error=" << error
                  << ", expected " << expected << ")\n";
        ++g_failures;
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: directory_tests <sandbox-root>\n";
        return 2;
    }
    const std::filesystem::path root(Utf8ToWide(argv[1]));

    // 新建、重复创建与嵌套创建
    ExpectDirectory((root / L"new-dir").wstring(), "create new directory");
    ExpectDirectory((root / L"new-dir").wstring(), "existing directory is accepted");
    ExpectDirectory((root / L"frontend" / L"assets").wstring(), "create nested directories");

    // 同名文件占用目录路径：应报 ERROR_DIRECTORY，而不是 filesystem 的 ERROR_ALREADY_EXISTS
    const auto file = root / L"not-a-directory";
    std::ofstream(file) << "x";
    ExpectDirectoryError(file.wstring(), ERROR_DIRECTORY, "file path is rejected as directory");

    // 空路径
    ExpectDirectoryError(L"", ERROR_INVALID_NAME, "empty path is rejected");

    // 契约：目录已存在即成功，不要求当前令牌可写（ACL 由 python driver 设置）。
    // 其子目录确实无法创建，必须如实报告拒绝访问。
    ExpectDirectory((root / L"locked").wstring(), "write-denied directory is accepted");
    ExpectDirectoryError((root / L"locked" / L"child").wstring(), ERROR_ACCESS_DENIED,
                         "child of write-denied directory is rejected");

    if (g_failures != 0) return 1;
    std::cout << "directory checks passed\n";
    return 0;
}
