#include "RmlKit/UI/Backend/LogRoute.h"

#include <atomic>
#include <string>

#if PLATFORM_WEB
#include <emscripten/emscripten.h>
#endif
#if RMLKIT_VIDEO
extern "C" {
#include <libavutil/log.h>
}
#endif

#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Models/Model.h"

namespace RmlKit::UI {

namespace {

#if RMLKIT_VIDEO
std::atomic<Model*> ffmpegModel = nullptr;
#endif

ReportLevel reportLevel(const Rml::Log::Type type) {
    switch (type) {
    case Rml::Log::LT_ALWAYS:
    case Rml::Log::LT_ERROR:
    case Rml::Log::LT_ASSERT:
        return ReportLevel::Error;
    case Rml::Log::LT_WARNING:
        return ReportLevel::Warning;
    default:
        return ReportLevel::Info;
    }
}

#if RMLKIT_VIDEO
ReportLevel reportLevel(const int ffmpegLevel) {
    if (ffmpegLevel <= AV_LOG_ERROR)
        return ReportLevel::Error;
    if (ffmpegLevel <= AV_LOG_WARNING)
        return ReportLevel::Warning;
    return ReportLevel::Info;
}
#endif

}

//! A click into a field can come before the window has the keyboard focus, as on the web; a single window then takes the text input.
SDL_Window* LogSystemInterface::keyboardWindow() {
    if (SDL_Window* focused = SDL_GetKeyboardFocus())
        return focused;
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* only = windows && count == 1 ? windows[0] : nullptr;
    SDL_free(windows);
    return only;
}

void LogSystemInterface::SetMouseCursor(const Rml::String& cursorName) {
    if (cursorName == "ew-resize")
        return static_cast<void>(SDL_SetCursor(horizontalResize.get()));
    if (cursorName == "ns-resize")
        return static_cast<void>(SDL_SetCursor(verticalResize.get()));
    SystemInterface_SDL::SetMouseCursor(cursorName);
}

void LogSystemInterface::ActivateKeyboard(const Rml::Vector2f caretPosition, const float lineHeight) {
    SDL_Window* focused = keyboardWindow();
    if (!focused)
        return;
    const SDL_Rect area{static_cast<int>(caretPosition.x), static_cast<int>(caretPosition.y), 1, static_cast<int>(lineHeight)};
    SDL_SetTextInputArea(focused, &area, 0);
    SDL_StartTextInput(focused);
#if PLATFORM_WEB
    EM_ASM({ if (Module.rmlkitKeyboardShown) Module.rmlkitKeyboardShown(); });
#endif
}

void LogSystemInterface::DeactivateKeyboard() {
    if (SDL_Window* focused = keyboardWindow())
        SDL_StopTextInput(focused);
#if PLATFORM_WEB
    EM_ASM({ if (Module.rmlkitKeyboardHidden) Module.rmlkitKeyboardHidden(); });
#endif
}

bool LogSystemInterface::LogMessage(const Rml::Log::Type type, const Rml::String& message) {
    if (!model)
        return SystemInterface_SDL::LogMessage(type, message);
    model->report(reportLevel(type), "ui", message);
    return true;
}

LogRoute::LogRoute(LogSystemInterface& system, Model& model) : system(system) {
    system.setModel(&model);
#if RMLKIT_VIDEO
    ffmpegModel = &model;
    av_log_set_callback(logFfmpeg);
#endif
}

LogRoute::~LogRoute() {
#if RMLKIT_VIDEO
    av_log_set_callback(av_log_default_callback);
    ffmpegModel = nullptr;
#endif
    system.setModel(nullptr);
}

#if RMLKIT_VIDEO
void LogRoute::logFfmpeg(void* context, const int level, const char* format, va_list arguments) {
    if (level > av_log_get_level())
        return;
    Model* const model = ffmpegModel;
    if (!model)
        return av_log_default_callback(context, level, format, arguments);
    //! FFmpeg writes the "[aac @ 0x...] " prefix only at the start of a line.
    thread_local int printPrefix = 1;
    char text[1024];
    av_log_format_line2(context, level, format, arguments, text, sizeof(text), &printPrefix);
    std::string line(text);
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
        line.pop_back();
    if (line.empty())
        return;
    Dispatcher::postUi([model, level, line = std::move(line)]() mutable { model->report(reportLevel(level), "video", std::move(line)); });
}
#endif

}
