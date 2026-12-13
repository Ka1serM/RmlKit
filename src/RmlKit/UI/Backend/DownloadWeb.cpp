#include "RmlKit/UI/Backend/Download.h"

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

namespace RmlKit::UI {

void download(SDL_Window*, const Rml::String& url, const Rml::String& fileName, DownloadFinished onFinished) {
    rmlkit_download(url.c_str(), fileName.c_str());
    onFinished(std::filesystem::path());
}

}
