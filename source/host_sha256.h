#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>
#include <cstring>
#include <vector>

struct Sha256 {
    BCRYPT_ALG_HANDLE algorithm{};
    BCRYPT_HASH_HANDLE hash{};
    std::vector<UCHAR> object;
    ~Sha256() {
        if (hash) BCryptDestroyHash(hash);
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    bool initialize() {
        DWORD length = 0, received = 0;
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
            BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&length),
                              sizeof(length), &received, 0) < 0) return false;
        object.resize(length);
        return BCryptCreateHash(algorithm, &hash, object.data(), length, nullptr, 0, 0) >= 0;
    }
    bool add(const BYTE* data, DWORD size) {
        return BCryptHashData(hash, const_cast<PUCHAR>(data), size, 0) >= 0;
    }
    bool matches(const char* expected) {
        UCHAR digest[32];
        if (BCryptFinishHash(hash, digest, sizeof(digest), 0) < 0) return false;
        char hex[65]{};
        for (size_t i = 0; i < sizeof(digest); ++i) sprintf_s(hex + i * 2, 3, "%02X", digest[i]);
        return strcmp(hex, expected) == 0;
    }
};
