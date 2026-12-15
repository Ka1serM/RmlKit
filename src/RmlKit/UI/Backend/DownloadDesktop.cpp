#include "RmlKit/UI/Backend/Download.h"

#include <format>
#include <fstream>
#include <memory>
#include <string>
#include <utility>

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>
#include <ixwebsocket/IXHttpClient.h>
#include <ixwebsocket/IXNetSystem.h>

#include "RmlKit/Core/Utf8Path.h"
#include "RmlKit/Rpc/SystemTls.h"
#include "RmlKit/UI/Backend/Dispatcher.h"

namespace RmlKit::UI {

namespace {

using Result = std::expected<std::filesystem::path, Core::Error>;

struct Request {
    Rml::String url;
    DownloadFinished onFinished;
};

void finish(DownloadFinished onFinished, Result result) {
    Dispatcher::postUi([onFinished = std::move(onFinished), result = std::move(result)]() mutable {
        onFinished(std::move(result));
    });
}

void SDLCALL onChosen(void* userdata, const char* const* files, int) {
    std::unique_ptr<Request> request(static_cast<Request*>(userdata));
    if (!files) {
        finish(std::move(request->onFinished), Core::fail("download.dialog", SDL_GetError()));
        return;
    }
    if (!files[0]) {
        finish(std::move(request->onFinished), Core::cancelled());
        return;
    }
    Dispatcher::run([url = std::move(request->url), target = Core::pathFromUtf8(files[0]),
                     onFinished = std::make_shared<DownloadFinished>(std::move(request->onFinished))](std::stop_token stop) {
        Result result = downloadToFile(url, target, stop);
        if (!result) {
            std::error_code ignored;
            std::filesystem::remove(target, ignored);
        }
        Dispatcher::postUi([onFinished, result = std::move(result)]() mutable {
            (*onFinished)(std::move(result));
        });
    });
}

}

std::expected<std::filesystem::path, Core::Error> downloadToFile(const Rml::String& url, const std::filesystem::path& target, const std::stop_token& stop) {
    std::ofstream file(target, std::ios::binary | std::ios::trunc);
    if (!file)
        return Core::fail("download.open", std::format("Cannot write {}.", Core::utf8(target)));
    ix::initNetSystem();
    ix::HttpClient client;
    client.setTLSOptions(Rpc::systemTlsOptions());
    ix::HttpRequestArgsPtr args = client.createRequest(url);
    args->compress = false;
    ix::HttpRequestArgs* raw = args.get();
    args->onChunkCallback = [&file, &stop, raw](const std::string& chunk) {
        file.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        if (!file || stop.stop_requested())
            raw->cancel = true;
    };
    const ix::HttpResponsePtr response = client.get(url, args);
    ix::uninitNetSystem();
    file.close();
    if (stop.stop_requested())
        return Core::cancelled();
    if (response->errorCode != ix::HttpErrorCode::Ok || !file)
        return Core::fail("download.transfer", std::format("{}: {}", url, response->errorMsg.empty() ? "cannot write the file" : response->errorMsg));
    if (response->statusCode != 200)
        return Core::fail("download.status", std::format("{}: HTTP {}", url, response->statusCode));
    return target;
}

std::expected<std::string, Core::Error> downloadToMemory(const Rml::String& url, const std::stop_token& stop) {
    ix::initNetSystem();
    ix::HttpClient client;
    client.setTLSOptions(Rpc::systemTlsOptions());
    ix::HttpRequestArgsPtr args = client.createRequest(url);
    args->compress = false;
    std::string body;
    ix::HttpRequestArgs* raw = args.get();
    args->onChunkCallback = [&body, &stop, raw](const std::string& chunk) {
        body.append(chunk);
        if (stop.stop_requested())
            raw->cancel = true;
    };
    const ix::HttpResponsePtr response = client.get(url, args);
    ix::uninitNetSystem();
    if (stop.stop_requested())
        return Core::cancelled();
    if (response->errorCode != ix::HttpErrorCode::Ok)
        return Core::fail("download.transfer", std::format("{}: {}", url, response->errorMsg));
    if (response->statusCode != 200)
        return Core::fail("download.status", std::format("{}: HTTP {}", url, response->statusCode));
    return body;
}

void download(SDL_Window* window, const Rml::String& url, const Rml::String& fileName, DownloadFinished onFinished) {
    auto request = std::make_unique<Request>(url, std::move(onFinished));
    SDL_ShowSaveFileDialog(&onChosen, request.release(), window, nullptr, 0, fileName.empty() ? nullptr : fileName.c_str());
}

}
