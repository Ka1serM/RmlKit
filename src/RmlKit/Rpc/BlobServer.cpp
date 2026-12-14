#include "RmlKit/Rpc/BlobServer.h"

#include <system_error>
#include <utility>

#include "RmlKit/Core/Utf8Path.h"
#include "RmlKit/Rpc/Password.h"

namespace RmlKit::Rpc {

namespace {
constexpr std::chrono::minutes idleLimit{10};

Core::Error expired() {
    return {"blob-expired", "The server forgot this transfer. Start it again."};
}
}

BlobServer::BlobServer(Server& server, BlobHooks hooks) : hooks(std::move(hooks)) {
    server.on<blobUploadStart>([this](Session& session, const std::string& key, const std::int64_t size) {
        return startUpload(session, key, size);
    });
    server.on<blobUploadChunk>([this](Session& session, const std::string& handle, const std::int64_t offset, const std::string& bytes) {
        return write(session, handle, offset, bytes);
    });
    server.onWorker<blobUploadFinish>([this](Session& session, const std::string& handle) {
        return finish(session, handle);
    });
    server.on<blobDownloadStart>([this](Session& session, const std::string& key, const std::int64_t offset) {
        return startDownload(session, key, offset);
    });
    server.on<blobDownloadChunk>([this](Session& session, const std::string& handle, const std::int64_t offset, const std::int64_t length) {
        return read(session, handle, offset, length);
    });
}

Result<BlobStart> BlobServer::startUpload(Session& session, const std::string& key, const std::int64_t size) {
    if (size < 0)
        return fail("bad-request", "A blob has a size of 0 or more.");
    Result<std::filesystem::path> path = hooks.upload(session, key, size);
    if (!path)
        return std::unexpected(std::move(path.error()));
    {
        const std::scoped_lock lock(mutex);
        dropIdleAndSamePath(*path);
    }
    std::error_code error;
    const std::uintmax_t existing = std::filesystem::file_size(*path, error);
    std::int64_t offset = error ? 0 : static_cast<std::int64_t>(existing);
    //! A partial file larger than the blob belongs to an older upload, so the upload starts again.
    if (offset > size) {
        if (std::filesystem::remove(*path, error); error)
            return fail("blob-file", std::format("The server cannot remove {}.", Core::utf8(*path)));
        offset = 0;
    }
    return open(session, key, *path, "ab", size, offset);
}

Result<BlobStart> BlobServer::startDownload(Session& session, const std::string& key, const std::int64_t offset) {
    Result<std::filesystem::path> path = hooks.download(session, key);
    if (!path)
        return std::unexpected(std::move(path.error()));
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(*path, error);
    if (error)
        return fail("blob-missing", std::format("The server cannot read the blob {}.", key));
    if (offset < 0 || offset > static_cast<std::int64_t>(size))
        return fail("blob-size", "The partial file is larger than the blob.");
    return open(session, key, *path, "rb", static_cast<std::int64_t>(size), offset);
}

Result<BlobStart> BlobServer::open(Session& session, const std::string& key, const std::filesystem::path& path, const char* mode, const std::int64_t size,
                                   const std::int64_t offset) {
    const std::scoped_lock lock(mutex);
    dropIdleAndSamePath(path);
    BlobFile file = openBlobFile(path, mode);
    if (!file || !seekBlobFile(file.get(), offset))
        return fail("blob-file", std::format("The server cannot open {}.", Core::utf8(path)));
    std::string handle = newToken();
    transfers.emplace(handle, Transfer{.user = session.user(),
                                       .key = key,
                                       .path = path,
                                       .file = std::move(file),
                                       .size = size,
                                       .offset = offset,
                                       .used = std::chrono::steady_clock::now()});
    return BlobStart{.transfer = std::move(handle), .offset = offset, .size = size};
}

void BlobServer::dropIdleAndSamePath(const std::filesystem::path& path) {
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(transfers, [&](const auto& entry) {
        return entry.second.path == path || now - entry.second.used > idleLimit;
    });
}

Result<BlobServer::Transfer*> BlobServer::find(Session& session, const std::string& handle, const std::int64_t offset) {
    const auto found = transfers.find(handle);
    if (found == transfers.end() || found->second.user != session.user())
        return std::unexpected(expired());
    Transfer& transfer = found->second;
    if (offset != transfer.offset)
        return fail("blob-offset", std::format("The transfer is at byte {}, not at byte {}.", transfer.offset, offset));
    transfer.used = std::chrono::steady_clock::now();
    return &transfer;
}

Result<std::int64_t> BlobServer::write(Session& session, const std::string& handle, const std::int64_t offset, const std::string& bytes) {
    const std::scoped_lock lock(mutex);
    const Result<Transfer*> found = find(session, handle, offset);
    if (!found)
        return std::unexpected(found.error());
    Transfer& transfer = **found;
    const auto length = static_cast<std::int64_t>(bytes.size());
    if (length > blobChunkSize || transfer.offset + length > transfer.size)
        return fail("bad-request", "The chunk goes past the end of the blob.");
    if (std::fwrite(bytes.data(), 1, bytes.size(), transfer.file.get()) != bytes.size()) {
        transfers.erase(handle);
        return fail("blob-file", "The server cannot write the blob.");
    }
    transfer.offset += length;
    return transfer.offset;
}

Result<void> BlobServer::finish(Session& session, const std::string& handle) {
    std::filesystem::path path;
    std::string key;
    {
        const std::scoped_lock lock(mutex);
        const auto found = transfers.find(handle);
        if (found == transfers.end() || found->second.user != session.user())
            return std::unexpected(expired());
        Transfer transfer = std::move(found->second);
        transfers.erase(found);
        if (transfer.offset != transfer.size)
            return fail("blob-offset", std::format("The server has {} of {} bytes.", transfer.offset, transfer.size));
        if (std::fclose(transfer.file.release()) != 0)
            return fail("blob-file", "The server cannot write the blob.");
        path = std::move(transfer.path);
        key = std::move(transfer.key);
    }
    return hooks.commit(session, key, path);
}

Result<std::string> BlobServer::read(Session& session, const std::string& handle, const std::int64_t offset, const std::int64_t length) {
    const std::scoped_lock lock(mutex);
    const Result<Transfer*> found = find(session, handle, offset);
    if (!found)
        return std::unexpected(found.error());
    Transfer& transfer = **found;
    if (length <= 0 || length > blobChunkSize || offset + length > transfer.size)
        return fail("bad-request", "The chunk goes past the end of the blob.");
    std::string bytes(static_cast<std::size_t>(length), '\0');
    if (std::fread(bytes.data(), 1, bytes.size(), transfer.file.get()) != bytes.size()) {
        transfers.erase(handle);
        return fail("blob-file", "The server cannot read the blob.");
    }
    transfer.offset += length;
    if (transfer.offset == transfer.size)
        transfers.erase(handle);
    return bytes;
}

}
