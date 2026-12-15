#include "RmlKit/Rpc/BlobTransfer.h"

#include <algorithm>
#include <format>
#include <system_error>
#include <utility>

#include "RmlKit/Core/Utf8Path.h"

namespace RmlKit::Rpc {

namespace {
//! A lost connection, a server that forgot the transfer, or a chunk that a closing connection lost only interrupts it: the server knows where to resume.
bool resumable(const Core::Error& error) {
    return error.code == "disconnected" || error.code == "blob-expired" || error.code == "blob-offset";
}

std::int64_t sizeOf(const std::filesystem::path& path) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    return error ? 0 : static_cast<std::int64_t>(size);
}
}

template <typename Value, typename Then>
auto BlobUpload::guarded(Then then) {
    return [weak = std::weak_ptr(self), generation = generation, then = std::move(then)](Result<Value> result) mutable {
        const std::shared_ptr<BlobUpload*> alive = weak.lock();
        if (!alive || (*alive)->finished || (*alive)->generation != generation)
            return;
        if (!result) {
            (*alive)->failed(std::move(result.error()));
            return;
        }
        then(**alive, std::move(*result));
    };
}

BlobUpload::BlobUpload(Client& client, std::string key, const std::filesystem::path& file, BlobDone done, BlobProgress progress)
    : client(client), key(std::move(key)), file(openBlobFile(file, "rb")), done(std::move(done)), progress(std::move(progress)), total(sizeOf(file)) {
    if (!this->file) {
        complete(Core::fail("blob-file", std::format("The app cannot read {}.", Core::utf8(file))));
        return;
    }
    start();
}

void BlobUpload::start() {
    ++generation;
    inFlight = 0;
    client.call<blobUploadStart>({key, total}, guarded<BlobStart>([](BlobUpload& upload, BlobStart started) {
                                     if (!seekBlobFile(upload.file.get(), started.offset)) {
                                         upload.complete(Core::fail("blob-file", "The app cannot read the file."));
                                         return;
                                     }
                                     std::get<0>(upload.chunk) = std::move(started.transfer);
                                     upload.sent = started.offset;
                                     upload.acknowledged = started.offset;
                                     upload.pump();
                                 }));
}

void BlobUpload::pump() {
    if (acknowledged == total) {
        finish();
        return;
    }
    while (inFlight < blobWindow && sent < total) {
        const std::int64_t length = std::min(blobChunkSize, total - sent);
        std::string& bytes = std::get<2>(chunk);
        bytes.resize(static_cast<std::size_t>(length));
        if (std::fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size()) {
            complete(Core::fail("blob-file", "The file became shorter while the app sent it."));
            return;
        }
        std::get<1>(chunk) = sent;
        sent += length;
        ++inFlight;
        client.call<blobUploadChunk>(chunk, guarded<std::int64_t>([](BlobUpload& upload, const std::int64_t offset) {
                                         --upload.inFlight;
                                         upload.acknowledged = offset;
                                         if (upload.progress)
                                             upload.progress(upload.acknowledged, upload.total);
                                         upload.pump();
                                     }));
    }
}

void BlobUpload::finish() {
    if (inFlight > 0)
        return;
    ++inFlight;
    client.call<blobUploadFinish>({std::get<0>(chunk)}, guarded<Done>([](BlobUpload& upload, Done) {
                                      upload.complete({});
                                  }));
}

void BlobUpload::failed(Core::Error error) {
    if (resumable(error)) {
        start();
        return;
    }
    complete(std::unexpected(std::move(error)));
}

void BlobUpload::complete(Result<void> result) {
    finished = true;
    file.reset();
    done(std::move(result));
}

template <typename Value, typename Then>
auto BlobDownload::guarded(Then then) {
    return [weak = std::weak_ptr(self), generation = generation, then = std::move(then)](Result<Value> result) mutable {
        const std::shared_ptr<BlobDownload*> alive = weak.lock();
        if (!alive || (*alive)->finished || (*alive)->generation != generation)
            return;
        if (!result) {
            (*alive)->failed(std::move(result.error()));
            return;
        }
        then(**alive, std::move(*result));
    };
}

BlobDownload::BlobDownload(Client& client, std::string key, const std::filesystem::path& file, BlobDone done, BlobProgress progress)
    : client(client), key(std::move(key)), file(openBlobFile(file, "ab")), done(std::move(done)), progress(std::move(progress)), written(sizeOf(file)) {
    if (!this->file) {
        complete(Core::fail("blob-file", std::format("The app cannot write {}.", Core::utf8(file))));
        return;
    }
    start();
}

void BlobDownload::start() {
    ++generation;
    inFlight = 0;
    client.call<blobDownloadStart>({key, written}, guarded<BlobStart>([](BlobDownload& download, BlobStart started) {
                                       if (download.written > started.size) {
                                           download.complete(Core::fail("blob-size", "The partial file is larger than the blob."));
                                           return;
                                       }
                                       download.transfer = std::move(started.transfer);
                                       download.total = started.size;
                                       download.requested = download.written;
                                       download.pump();
                                   }));
}

void BlobDownload::pump() {
    if (written == total) {
        complete(std::fflush(file.get()) == 0 ? Result<void>{} : Core::fail("blob-file", "The app cannot write the file."));
        return;
    }
    while (inFlight < blobWindow && requested < total) {
        const std::int64_t length = std::min(blobChunkSize, total - requested);
        const std::int64_t offset = requested;
        requested += length;
        ++inFlight;
        client.call<blobDownloadChunk>({transfer, offset, length}, guarded<std::string>([](BlobDownload& download, const std::string& bytes) {
                                           --download.inFlight;
                                           if (std::fwrite(bytes.data(), 1, bytes.size(), download.file.get()) != bytes.size()) {
                                               download.complete(Core::fail("blob-file", "The app cannot write the file."));
                                               return;
                                           }
                                           download.written += static_cast<std::int64_t>(bytes.size());
                                           if (download.progress)
                                               download.progress(download.written, download.total);
                                           download.pump();
                                       }));
    }
}

void BlobDownload::failed(Core::Error error) {
    if (resumable(error)) {
        start();
        return;
    }
    complete(std::unexpected(std::move(error)));
}

void BlobDownload::complete(Result<void> result) {
    finished = true;
    file.reset();
    done(std::move(result));
}

}
