#include "FileDigest.h"

#include <windows.h>
#include <bcrypt.h>

#include <cctype>
#include <string>
#include <vector>

#pragma comment(lib, "Bcrypt.lib")

namespace {

constexpr size_t kHashChunkBytes = 64 * 1024;

struct AlgorithmHandle {
    BCRYPT_ALG_HANDLE value = nullptr;
    ~AlgorithmHandle() {
        if (value) BCryptCloseAlgorithmProvider(value, 0);
    }
};

struct HashHandle {
    BCRYPT_HASH_HANDLE value = nullptr;
    ~HashHandle() {
        if (value) BCryptDestroyHash(value);
    }
};

struct FileHandle {
    HANDLE value = INVALID_HANDLE_VALUE;
    explicit FileHandle(HANDLE handle) : value(handle) {}
    ~FileHandle() {
        if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
    explicit operator bool() const { return value != INVALID_HANDLE_VALUE; }
};

} // namespace

bool ComputeFileSha256(const std::wstring& path,
                       std::string& digestHex,
                       std::string& error) {
    digestHex.clear();

    AlgorithmHandle algorithm;
    if (BCryptOpenAlgorithmProvider(&algorithm.value, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) {
        error = "Failed to initialize SHA-256";
        return false;
    }

    DWORD objectLength = 0;
    DWORD hashLength = 0;
    DWORD resultLength = 0;
    if (BCryptGetProperty(algorithm.value, BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength), &resultLength, 0) < 0 ||
        BCryptGetProperty(algorithm.value, BCRYPT_HASH_LENGTH,
            reinterpret_cast<PUCHAR>(&hashLength), sizeof(hashLength), &resultLength, 0) < 0) {
        error = "Failed to query SHA-256 properties";
        return false;
    }

    std::vector<UCHAR> hashObject(objectLength);
    std::vector<UCHAR> hashBytes(hashLength);

    HashHandle hash;
    if (BCryptCreateHash(algorithm.value, &hash.value, hashObject.data(), objectLength,
            nullptr, 0, 0) < 0) {
        error = "Failed to create SHA-256 hash";
        return false;
    }

    // 仅共享读取：摘要计算期间拒绝其他进程写入/删除该文件。
    FileHandle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) {
        error = "Failed to open downloaded file for hashing";
        return false;
    }

    std::vector<UCHAR> buffer(kHashChunkBytes);
    while (true) {
        DWORD bytesRead = 0;
        if (!ReadFile(file.value, buffer.data(), static_cast<DWORD>(buffer.size()),
                &bytesRead, nullptr)) {
            error = "Failed to read downloaded file for hashing";
            return false;
        }
        if (bytesRead == 0) break;
        if (BCryptHashData(hash.value, buffer.data(), bytesRead, 0) < 0) {
            error = "Failed to hash downloaded file";
            return false;
        }
    }

    if (BCryptFinishHash(hash.value, hashBytes.data(), hashLength, 0) < 0) {
        error = "Failed to finalize SHA-256";
        return false;
    }

    constexpr char kHex[] = "0123456789abcdef";
    digestHex.reserve(hashBytes.size() * 2);
    for (const UCHAR byte : hashBytes) {
        digestHex.push_back(kHex[byte >> 4]);
        digestHex.push_back(kHex[byte & 0x0f]);
    }
    return true;
}

bool IsSha256HexDigest(const std::string& digest) {
    if (digest.size() != 64) {
        return false;
    }
    for (const char ch : digest) {
        if (!std::isxdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

std::string NormalizeSha256Digest(const std::string& rawDigest) {
    constexpr char kPrefix[] = "sha256:";
    constexpr size_t kPrefixLength = sizeof(kPrefix) - 1;
    if (rawDigest.size() != kPrefixLength + 64 ||
        rawDigest.compare(0, kPrefixLength, kPrefix) != 0) {
        return {};
    }

    std::string digest = rawDigest.substr(kPrefixLength);
    for (char& ch : digest) {
        const unsigned char value = static_cast<unsigned char>(ch);
        if (!std::isxdigit(value)) {
            return {};
        }
        ch = static_cast<char>(std::tolower(value));
    }
    return digest;
}
