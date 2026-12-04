#include "build_profile.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <fstream>

std::optional<const ddpatch::BuildProfile*> identifyBuild(const wchar_t* path) {
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (!file || BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
    {
        return std::nullopt;
    }
    bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    std::array<unsigned char, 65536> buffer{};
    while (ok && file.read(reinterpret_cast<char*>(buffer.data()), buffer.size()).gcount() != 0)
    {
        ok = BCryptHashData(hash, buffer.data(), static_cast<ULONG>(file.gcount()), 0) >= 0;
    }
    std::array<unsigned char, 32> digest{};
    ok = ok && file.eof() && !file.bad() &&
        BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) >= 0;
    if (hash)
    {
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok)
    {
        return std::nullopt;
    }
    for (const auto* build : {&ddpatch::gogX64, &ddpatch::steamX64})
    {
        if (digest == build->sha256)
        {
            return build;
        }
    }
    return nullptr;
}

std::optional<bool> checkSupportedBuild(const wchar_t* path) {
    const auto profile = identifyBuild(path);
    if (!profile)
    {
        return std::nullopt;
    }
    return *profile != nullptr;
}

