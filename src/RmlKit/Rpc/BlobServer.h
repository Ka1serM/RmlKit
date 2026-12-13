#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

#include "RmlKit/Core/StdGaps.h"
#include "RmlKit/Rpc/Blob.h"
#include "RmlKit/Rpc/Server.h"

namespace RmlKit::Rpc {

struct BlobHooks {
    //! Allows or refuses an upload and gives the file for its bytes. The file outlives reconnects; its size is where the upload resumes.
    std::move_only_function<Result<std::filesystem::path>(Session& session, const std::string& key, std::int64_t size)> upload;
    //! Runs on a worker thread when the file holds every byte: checks the file and moves it to its place.
    std::move_only_function<Result<void>(Session& session, const std::string& key, const std::filesystem::path& file)> commit;
    //! Allows or refuses a download, and gives the file to read.
    std::move_only_function<Result<std::filesystem::path>(Session& session, const std::string& key)> download;
};

//! Serves blobUpload* and blobDownload* on the server, in chunks of blobChunkSize from and to files.
class BlobServer final {
public:
    BlobServer(Server& server, BlobHooks hooks);
    BlobServer(const BlobServer&) = delete;
    BlobServer& operator=(const BlobServer&) = delete;

private:
    struct Transfer {
        std::string user;
        std::string key;
        std::filesystem::path path;
        BlobFile file;
        std::int64_t size = 0;
        std::int64_t offset = 0;
        std::chrono::steady_clock::time_point used;
    };

    Result<BlobStart> startUpload(Session& session, const std::string& key, std::int64_t size);
    Result<std::int64_t> write(Session& session, const std::string& handle, std::int64_t offset, const std::string& bytes);
    Result<void> finish(Session& session, const std::string& handle);
    Result<BlobStart> startDownload(Session& session, const std::string& key, std::int64_t offset);
    Result<std::string> read(Session& session, const std::string& handle, std::int64_t offset, std::int64_t length);
    Result<BlobStart> open(Session& session, const std::string& key, const std::filesystem::path& path, const char* mode, std::int64_t size,
                           std::int64_t offset);
    Result<Transfer*> find(Session& session, const std::string& handle, std::int64_t offset);
    void dropIdleAndSamePath(const std::filesystem::path& path);

    BlobHooks hooks;
    std::mutex mutex;
    std::unordered_map<std::string, Transfer> transfers;
};

}
