#include "RmlKit/UI/Backend/Application.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <iterator>
#include <limits>

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Backend/StartArguments.h"
#include "RmlKit/UI/Backend/Styles.h"
#include "RmlKit/UI/Backend/UiTools.h"
#include "RmlKit/UI/Backend/WindowButtonLayout.h"

namespace RmlKit::UI {

namespace {

//! An app with a tray that the autostart entry started keeps its window hidden until the user opens it from the tray.
WindowOptions mainWindowOptions(const AppIdentity& identity, WindowOptions options) {
    options.hidden = options.hidden || (identity.tray && getStartArguments().background);
    return options;
}

}

Application::Sdl::Sdl(const AppIdentity& identity) {
    SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");
    setPlatformHints();
    getWindowButtonLayout();
    //! On Wayland, the app id must match the name of the launcher.
    if (!SDL_SetAppMetadata(PRODUCT_NAME, PRODUCT_VERSION, identity.id.c_str()))
        fatal(std::format("SDL_SetAppMetadata failed: {}", SDL_GetError()));
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO))
        fatal(std::format("SDL_Init failed: {}", SDL_GetError()));
}

Application::Sdl::~Sdl() {
    SDL_Quit();
}

Application::Application(const AppIdentity& identity, const WindowOptions& options)
    : sdl(identity), window(device, mainWindowOptions(identity, options)), rml(window), view(window, "main", options.textSelection,
                                                                                             [this] {
                                                                                                 closeRequested();
                                                                                             }),
      logRoute(rml.getSystem(), getModel()), linkDrag(getContext(), getModel(), window.getNative()), fileDrop(getContext(), window.getNative()),
      router(getContext(), getModel()), messageBoxes(getContext(), getModel()), logs(getModel()), sideNav(getModel()) {
#ifndef NDEBUG
    devTools.emplace(getContext(), router);
#endif
    wakeEvent = SDL_RegisterEvents(1);
    if (wakeEvent == 0)
        fatal(std::format("SDL_RegisterEvents failed: {}", SDL_GetError()));
    startPlatform();
    if (!identity.server.empty()) {
        server = std::make_unique<Rpc::Client>(identity.server, identity.id);
        showSession();
        server->onSession([this] {
            showSession();
        });
    }
    if (auto installed = installDesktopEntry(identity); !installed)
        getModel().report(ReportLevel::Warning, "desktop", std::format("The launcher is not installed: {}", installed.error().message));
#if !PLATFORM_WEB
    if (const std::uint16_t port = getStartArguments().mcpPort) {
        tools = uiTools(*this);
        mcp = std::make_unique<McpServer>(port, identity.id, tools);
    }
#endif
}

Scope::Scope(Application* application) : Scope(application->getModel(), application->server.get()) {}

void Application::showSession() {
    sessionState = SessionView{.loggedIn = server->isLoggedIn(), .user = server->getUser()};
    router.recheck();
}

Application::~Application() {
    if (wakeTimer)
        SDL_RemoveTimer(wakeTimer);
    stopPlatform();
}

void Application::removeClosedWindows() {
    std::erase_if(windows, [this](const std::unique_ptr<SecondaryWindow>& secondary) {
        if (secondary->isOpen())
            return false;
        windowClosed(*secondary);
#if PLATFORM_WEB
        for (SecondaryWindow** reference : {&pointerWindow, &keyWindow, &draggedWindow})
            if (*reference == secondary.get())
                *reference = nullptr;
#endif
        return true;
    });
}

double Application::nextFrameDelay() const {
    constexpr double waitSeconds = 0.05;
    double delay = waits.empty() ? view.nextFrameDelay() : std::min(view.nextFrameDelay(), waitSeconds);
    for (const std::unique_ptr<SecondaryWindow>& secondary : windows)
        delay = std::min(delay, secondary->getView().nextFrameDelay());
    return delay;
}

void Application::setStatsShown(const bool shown) {
    statsShown = shown;
    framePending = true;
    view.setStatsShown(shown);
#if !PLATFORM_WEB
    for (const std::unique_ptr<SecondaryWindow>& secondary : windows)
        secondary->getView().setStatsShown(shown);
#endif
}

void Application::setScale(const float value) {
    scale = value;
    framePending = true;
    view.setScale(value);
    for (const std::unique_ptr<SecondaryWindow>& secondary : windows)
        secondary->getView().setScale(value);
    scaleChanged(value);
}

void Application::stepScale(const int direction) {
    constexpr std::array levels{0.5f, 0.67f, 0.75f, 0.8f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 1.75f, 2.0f};
    if (direction == 0)
        return setScale(1.0f);
    if (direction > 0) {
        const auto next = std::ranges::upper_bound(levels, scale + 1e-3f);
        return setScale(next == levels.end() ? levels.back() : *next);
    }
    const auto next = std::ranges::lower_bound(levels, scale - 1e-3f);
    setScale(next == levels.begin() ? levels.front() : *std::prev(next));
}

#if !PLATFORM_WEB
//! A touchpad sends many small wheel steps, so they add up to whole notches before the scale steps.
bool Application::zoom(const SDL_Event& event) {
#if defined(SDL_PLATFORM_APPLE)
    constexpr SDL_Keymod command = SDL_KMOD_GUI;
#else
    constexpr SDL_Keymod command = SDL_KMOD_CTRL;
#endif
    if (event.type == SDL_EVENT_MOUSE_WHEEL && (SDL_GetModState() & command)) {
        wheelZoom += event.wheel.y;
        for (; wheelZoom >= 1.0f; wheelZoom -= 1.0f)
            stepScale(1);
        for (; wheelZoom <= -1.0f; wheelZoom += 1.0f)
            stepScale(-1);
        return true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN || !(event.key.mod & command))
        return false;
    switch (event.key.key) {
    case SDLK_EQUALS:
    case SDLK_PLUS:
    case SDLK_KP_PLUS:
        stepScale(1);
        return true;
    case SDLK_MINUS:
    case SDLK_KP_MINUS:
        stepScale(-1);
        return true;
    case SDLK_0:
    case SDLK_KP_0:
        stepScale(0);
        return true;
    default:
        return false;
    }
}
#endif

void Application::closeDocuments() {
#ifndef NDEBUG
    //! The debugger owns documents of the context, and RmlUi crashes when they unload before it shuts down.
    devTools.reset();
#endif
    getContext().UnloadAllDocuments();
    //! RmlUi releases unloaded documents, and with them their elements, in the next update.
    getContext().Update();
}

void Application::handle(const SDL_Event& event) {
    framePending = true;
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
        if (pendingMotion
            && (pendingMotion->motion.windowID != event.motion.windowID || pendingMotion->motion.which != event.motion.which
                || pendingMotion->motion.state != event.motion.state))
            flushMotion();
        if (pendingMotion) {
            SDL_Event merged = event;
            merged.motion.xrel += pendingMotion->motion.xrel;
            merged.motion.yrel += pendingMotion->motion.yrel;
            pendingMotion = merged;
        } else {
            pendingMotion = event;
        }
        return;
    }
    flushMotion();
    SDL_Event copy = event;
    dispatch(copy);
}

void Application::flushMotion() {
    if (!pendingMotion)
        return;
    SDL_Event motion = *pendingMotion;
    pendingMotion.reset();
    dispatch(motion);
}

bool Application::iterate() {
    flushMotion();
    if (!running)
        return false;
    std::erase_if(waits, [](std::move_only_function<bool()>& wait) {
        return wait();
    });
    constexpr double dueWithinSeconds = 0.001;
    if (framePending || nextFrameDelay() <= dueWithinSeconds) {
        framePending = false;
        removeClosedWindows();
        draw();
    }
    scheduleNextFrame();
    return running;
}

void Application::dispatch(SDL_Event& event) {
    if (event.type == wakeEvent)
        return;
    if (event.type == SDL_EVENT_SYSTEM_THEME_CHANGED)
        Styles::systemThemeChanged();
    if (dispatcher.dispatch(event))
        return;
#if !PLATFORM_WEB
    if (zoom(event))
        return;
#endif
    if (routeToWindow(event))
        return;
    if (handleEvent(event))
        return;
    linkDrag.handle(event);
    fileDrop.handle(event);
#ifndef NDEBUG
    if (devTools && devTools->handle(event))
        return;
#endif
    if (event.type == SDL_EVENT_QUIT) {
        running = false;
        return;
    }
    view.handle(event);
}

}
