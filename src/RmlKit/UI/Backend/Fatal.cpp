#include "RmlKit/UI/Backend/Fatal.h"

#include <cstdio>
#include <cstdlib>
#include <format>
#include <string>

#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_stdinc.h>
#if PLATFORM_WEB
#include <emscripten/emscripten.h>
#endif

namespace RmlKit::UI {

#if PLATFORM_WEB
namespace {

EM_JS(void, showPageError, (const char* text), { Module.rmlkitShowError(UTF8ToString(text)); });

}
#endif

void showError(const std::string_view message) {
    const std::string text(message);
    std::fprintf(stderr, "%s: %s\n", PRODUCT_NAME, text.c_str());
#if PLATFORM_WEB
    showPageError(text.c_str());
    return;
#endif
#if PLATFORM_LINUX
    //! SDL shows the box with zenity, and GTK's GPU renderer fails or crashes when the GPU is what failed.
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "GSK_RENDERER", "cairo", true);
#endif
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, PRODUCT_NAME, text.c_str(), nullptr);
}

void fatal(const std::string_view message) {
    showError(message);
    std::_Exit(EXIT_FAILURE);
}

void fatal(const std::string_view message, const NoorRHI::Error& error) {
    const std::string details = std::format("{}: {}", message, error.message);
    if (error.code == NoorRHI::ErrorCode::OutOfMemory)
        fatal(std::format("The graphics card has no free memory. Close other programs that use it, such as games or AI models, and start {} again.\n\n{}",
                          PRODUCT_NAME, details));
    if (error.code == NoorRHI::ErrorCode::DeviceLost)
        fatal(std::format("The graphics card stopped responding. Start {} again; if this happens again, update the graphics driver.\n\n{}", PRODUCT_NAME, details));
    fatal(details);
}

}
