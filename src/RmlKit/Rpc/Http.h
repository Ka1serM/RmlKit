#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "RmlKit/Core/StdGaps.h"
#include "RmlKit/Rpc/Method.h"

class HttpRequest;

namespace hv {
struct HttpContext;
}

namespace RmlKit::Rpc {

//! The file that a download handler gives: the server streams it from the disk with Range support.
struct Download {
    std::filesystem::path file;
    //! The name in Content-Disposition: attachment, which the browser saves the file as.
    std::string fileName;
};

//! Takes the rest of the path after the prefix, for example the token of "/files/<token>". A failure answers 403 with its message.
using DownloadHandler = std::move_only_function<Result<Download>(std::string_view rest)>;

//! The HTTP requests next to the WebSocket: the downloads first, then the static files of the web folder.
class HttpRoutes final {
public:
    HttpRoutes(std::filesystem::path webFolder, std::recursive_mutex& handlerMutex);

    void addDownload(std::string prefix, DownloadHandler handler);
    //! The status for a request that is not a WebSocket handshake: HTTP_STATUS_NEXT for a GET or HEAD without a body.
    int admit(HttpRequest& request) const;
    int handle(const std::shared_ptr<hv::HttpContext>& context);

private:
    int download(const std::shared_ptr<hv::HttpContext>& context, DownloadHandler& handler, std::string_view rest);
    int serveStatic(const std::shared_ptr<hv::HttpContext>& context, std::string_view path);

    std::filesystem::path webFolder;
    std::recursive_mutex& handlerMutex;
    std::vector<std::pair<std::string, DownloadHandler>> downloads;
};

}
