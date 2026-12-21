#include "RmlKit/UI/Main.h"

#include <format>
#include <string>

#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Backend/StartArguments.h"

#define SDL_MAIN_HANDLED
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_main.h>
#if PLATFORM_WEB
#include <utility>

#include <emscripten/emscripten.h>
#endif

namespace RmlKit::UI {

namespace {

SDL_AppResult fail(const Core::Error& error) {
    showError(error.message);
    return SDL_APP_FAILURE;
}

void stop(Application& app) {
    app.stopJobs();
    if (auto stopped = app.shutdown(); !stopped)
        fail(stopped.error());
}

#if PLATFORM_WEB
EM_JS(void, applyPendingResize, (), { Module.rmlkitApplyResize(); });
EM_JS(void, showFirstFrame, (), { Module.rmlkitShowFirstFrame(); });

bool resizePending = false;

//! The page resizes the canvas only here, right before the frame draws, so the browser never shows the canvas cleared.
SDL_AppResult iterate(Application& app) {
    if (std::exchange(resizePending, false))
        applyPendingResize();
    SDL_Event event;
    while (SDL_PollEvent(&event))
        app.handle(event);
    const bool running = app.iterate();
    static bool shown = false;
    if (!shown) {
        showFirstFrame();
        shown = true;
    }
    return running ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
}
#else
SDL_AppResult iterate(Application& app) {
    return app.iterate() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
}
#endif

int enter(int argc, char** argv, const SDL_AppInit_func init) {
    SDL_SetMainReady();
    return SDL_EnterAppMainCallbacks(
        argc, argv, init,
        [](void* state) {
            return iterate(*static_cast<Application*>(state));
        },
        [](void* state, SDL_Event* event) {
            static_cast<Application*>(state)->handle(*event);
            return SDL_APP_CONTINUE;
        },
        [](void* state, SDL_AppResult) {
            const std::unique_ptr<Application> app(static_cast<Application*>(state));
            if (app)
                stop(*app);
        });
}

}

SDL_AppResult startApplication(void** state, std::unique_ptr<Application> app) {
    if (auto started = app->startup(); !started)
        return fail(started.error());
    *state = app.release();
    return SDL_APP_CONTINUE;
}

int enterMainCallbacks(int argc, char** argv, const NoorRHI::DeviceNeeds& needs, const SDL_AppInit_func init) {
    readStartArguments(argc, argv);
    Window::setDeviceNeeds(needs);
#if PLATFORM_WEB
    NoorRHI::requestDevice(needs, [argc, argv, init](const std::expected<void, NoorRHI::Error> ready) {
        if (!ready)
            return showError(
                std::format("{} needs WebGPU, which this browser does not give the page. Open it in a current Chrome, Edge, Safari or Firefox.\n\n{}",
                            PRODUCT_NAME, ready.error().message));
        enter(argc, argv, init);
    });
    return 0;
#else
    return enter(argc, argv, init);
#endif
}

}

#if PLATFORM_WEB
extern "C" EMSCRIPTEN_KEEPALIVE void rmlkit_resize_pending() {
    RmlKit::UI::resizePending = true;
}
#endif
