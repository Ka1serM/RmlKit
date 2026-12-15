#include "RmlKit/UI/Backend/Download.h"

#include <format>
#include <utility>

#include <emscripten/em_js.h>

EM_JS(void, rmlkit_download, (const char* url, const char* fileName), {
    const link = document.createElement('a');
    link.href = UTF8ToString(url);
    link.download = UTF8ToString(fileName);
    link.rel = 'noopener';
    document.body.appendChild(link);
    link.click();
    link.remove();
});

//! A worker may send a blocking request with a binary response, so the body waits in the worker until the C++ side has room for it.
EM_JS(int, rmlkit_fetch_body, (const char* url), {
    const request = new XMLHttpRequest();
    request.open('GET', UTF8ToString(url), false);
    request.responseType = 'arraybuffer';
    try {
        request.send();
    } catch (error) {
        return 0;
    }
    self.rmlkitBody = new Uint8Array(request.response || new ArrayBuffer(0));
    return request.status;
});

EM_JS(int, rmlkit_body_size, (), { return self.rmlkitBody.length; });

EM_JS(void, rmlkit_take_body, (char* target), {
    HEAPU8.set(self.rmlkitBody, target);
    delete self.rmlkitBody;
});

namespace RmlKit::UI {

std::expected<std::string, Core::Error> downloadToMemory(const Rml::String& url, const std::stop_token&) {
    const int status = rmlkit_fetch_body(url.c_str());
    if (status == 0)
        return Core::fail("download.transfer", std::format("{}: the request failed", url));
    std::string body(static_cast<std::size_t>(rmlkit_body_size()), '\0');
    rmlkit_take_body(body.data());
    if (status != 200)
        return Core::fail("download.status", std::format("{}: HTTP {}", url, status));
    return body;
}

void download(SDL_Window*, const Rml::String& url, const Rml::String& fileName, DownloadFinished onFinished) {
    rmlkit_download(url.c_str(), fileName.c_str());
    onFinished(std::filesystem::path());
}

}
