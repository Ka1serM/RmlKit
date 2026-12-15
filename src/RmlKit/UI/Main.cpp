#include "RmlKit/UI/Main.h"

#include <format>
#include <string>

#include "RmlKit/UI/Backend/Autostart.h"
#include "RmlKit/UI/Backend/Fatal.h"

#define SDL_MAIN_HANDLED
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_main.h>
#if PLATFORM_WEB
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>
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
EM_JS(void, showPageColours, (const char* background, const char* text), { Module.rmlkitSetPageColours(UTF8ToString(background), UTF8ToString(text)); });

std::string hex(const Rml::Colourb colour) {
    return std::format("#{:02x}{:02x}{:02x}", colour.red, colour.green, colour.blue);
}

//! The page takes the colours of the app's document, so it shows them before the first frame and on the next visit.
void followPageColours() {
    static Rml::Colourb shownBackground;
    static Rml::Colourb shownText;
    Rml::Context* context = Rml::GetContext(0);
    if (!context)
        return;
    for (int index = 0; index < context->GetNumDocuments(); ++index) {
        const Rml::ElementDocument& document = *context->GetDocument(index);
        const Rml::Colourb background = document.GetComputedValues().background_color();
        if (!document.IsVisible() || background.alpha == 0)
            continue;
        const Rml::Colourb text = document.GetComputedValues().color();
        if (background == shownBackground && text == shownText)
            return;
        shownBackground = background;
        shownText = text;
        showPageColours(hex(background).c_str(), hex(text).c_str());
        return;
    }
}

//! The page resizes the canvas only here, right before the frame draws, so the browser never shows the canvas cleared.
SDL_AppResult iterate(Application& app) {
    applyPendingResize();
    SDL_Event event;
    while (SDL_PollEvent(&event))
        app.handle(event);
    const bool running = app.iterate();
    followPageColours();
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
