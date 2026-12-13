#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>

#include "RmlKit/Rpc/Method.h"

namespace RmlKit::Rpc {

//! A chunk message stays below the default ServerOptions::maxMessageSize of 1 MiB.
inline constexpr std::int64_t blobChunkSize = 256 * 1024;
//! The chunks that one transfer has in flight, so a transfer queues at most 2 MiB on the server.
inline constexpr int blobWindow = 8;

struct BlobStart {
    std::string transfer;
    std::int64_t offset = 0;
    std::int64_t size = 0;
};

inline constexpr Method<BlobStart(std::string key, std::int64_t size)> blobUploadStart;
inline constexpr Method<std::int64_t(std::string transfer, std::int64_t offset, std::string bytes)> blobUploadChunk;
inline constexpr Method<void(std::string transfer)> blobUploadFinish;
inline constexpr Method<BlobStart(std::string key, std::int64_t offset)> blobDownloadStart;
inline constexpr Method<std::string(std::string transfer, std::int64_t offset, std::int64_t length)> blobDownloadChunk;

struct BlobFileCloser {
    void operator()(std::FILE* file) const { std::fclose(file); }
};
using BlobFile = std::unique_ptr<std::FILE, BlobFileCloser>;

inline BlobFile openBlobFile(const std::filesystem::path& path, const char* mode) {
#if defined(_WIN32)
    const std::wstring wideMode(mode, mode + std::char_traits<char>::length(mode));
    return BlobFile(_wfopen(path.c_str(), wideMode.c_str()));
#else
    return BlobFile(std::fopen(path.c_str(), mode));
#endif
}

inline bool seekBlobFile(std::FILE* file, const std::int64_t offset) {
#if defined(_WIN32)
    return _fseeki64(file, offset, SEEK_SET) == 0;
#else
    return fseeko(file, static_cast<off_t>(offset), SEEK_SET) == 0;
#endif
}

}
