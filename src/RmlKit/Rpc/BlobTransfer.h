#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <tuple>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Core/StdGaps.h"
#include "RmlKit/Rpc/Blob.h"
#include "RmlKit/Rpc/Client.h"

namespace RmlKit::Rpc {

using BlobDone = std::move_only_function<void(Result<void>)>;
using BlobProgress = std::move_only_function<void(std::int64_t transferred, std::int64_t size)>;

//! Sends a file as the blob key in chunks and resumes after a lost connection; done runs once. Destroy it before the client.
class BlobUpload final {
public:
    BlobUpload(Client& client, std::string key, const std::filesystem::path& file, BlobDone done, BlobProgress progress = {});
    BlobUpload(const BlobUpload&) = delete;
    BlobUpload& operator=(const BlobUpload&) = delete;

    std::int64_t transferred() const { return acknowledged; }
    std::int64_t size() const { return total; }

private:
    void start();
    void pump();
    void finish();
    void failed(Core::Error error);
    void complete(Result<void> result);
    template <typename Value, typename Then>
    auto guarded(Then then);

    Client& client;
    std::string key;
    BlobFile file;
    BlobDone done;
    BlobProgress progress;
    std::tuple<std::string, std::int64_t, std::string> chunk;
    std::int64_t total = 0;
    std::int64_t sent = 0;
    std::int64_t acknowledged = 0;
    int inFlight = 0;
    std::uint64_t generation = 0;
    bool finished = false;
    std::shared_ptr<BlobUpload*> self = std::make_shared<BlobUpload*>(this);
};

//! Receives the blob key into a file in chunks and resumes at the size of the file; done runs once. Destroy it before the client.
class BlobDownload final {
public:
    BlobDownload(Client& client, std::string key, const std::filesystem::path& file, BlobDone done, BlobProgress progress = {});
    BlobDownload(const BlobDownload&) = delete;
    BlobDownload& operator=(const BlobDownload&) = delete;

    std::int64_t transferred() const { return written; }
    std::int64_t size() const { return total; }

private:
    void start();
    void pump();
    void failed(Core::Error error);
    void complete(Result<void> result);
    template <typename Value, typename Then>
    auto guarded(Then then);

    Client& client;
    std::string key;
    BlobFile file;
    BlobDone done;
    BlobProgress progress;
    std::string transfer;
    std::int64_t total = 0;
    std::int64_t requested = 0;
    std::int64_t written = 0;
    int inFlight = 0;
    std::uint64_t generation = 0;
    bool finished = false;
    std::shared_ptr<BlobDownload*> self = std::make_shared<BlobDownload*>(this);
};

}
