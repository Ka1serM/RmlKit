#pragma once

#include <expected>
#include <memory>
#include <vector>
#include <optional>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>

#include "RmlKit/Core/Error.h"
#include "RmlKit/UI/Backend/DevTools.h"
#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Backend/FileDrop.h"
#include "RmlKit/UI/Backend/LinkDrag.h"
#include "RmlKit/UI/Backend/LogRoute.h"
#include "RmlKit/UI/Backend/MessageBoxService.h"
#include "RmlKit/UI/Backend/RmlRuntime.h"
#include "RmlKit/UI/Backend/Router.h"
#include "RmlKit/UI/Backend/SecondaryWindow.h"
#include "RmlKit/UI/Backend/Window.h"
#include "RmlKit/UI/Backend/WindowView.h"
#include "RmlKit/UI/Controllers/LogsController.h"
#include "RmlKit/UI/Models/Model.h"

namespace RmlKit::UI {

//! The id names the app to the desktop: the Wayland app id, and the name of the Linux launcher, which shows the comment and lies in the categories.
struct AppIdentity {
    Rml::String id;
    Rml::String comment;
    Rml::String categories;
};

class Application {
public:
    explicit Application(const AppIdentity& identity, const WindowOptions& options = {});
    virtual ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    //! An app that needs more of the GPU than the WebGPU defaults hides this with its own needs; run<App> asks the browser for them before the app starts.
    static constexpr NoorRHI::DeviceNeeds deviceNeeds{};

    virtual std::expected<void, Core::Error> startup() = 0;
    virtual std::expected<void, Core::Error> shutdown() = 0;

    void handle(const SDL_Event& event);
    bool iterate();
    void stopJobs() { dispatcher.stopJobs(); }

protected:
    Model& getModel() { return view.getModel(); }
    Router& getRouter() { return router; }
    Hotkeys& getHotkeys() { return view.getHotkeys(); }
    Rml::Context& getContext() { return view.getContext(); }
    Renderer& getRenderer() { return window.getRenderer(); }
    SDL_Window* getWindow() const { return window.getNative(); }
#if RMLKIT_VIDEO
    VideoStore& getVideos() { return rml.getVideos(); }
#endif

    //! Draws the frame statistics over every window, the ones that open later too; on the web, over the main window, which also draws the overlays.
    void setStatsShown(bool shown);
    bool areStatsShown() const { return statsShown; }
    //! Scales every dp size in every window, the ones that open later too: 1 is the display's own size. On the desktop, Ctrl and the wheel, Ctrl+Plus, Ctrl+Minus and Ctrl+0 step it like a browser zoom; on the web the browser zooms the page itself.
    void setScale(float value);
    float getScale() const { return scale; }
    //! Steps the scale up or down through the browser zoom levels, or back to 1 for 0.
    void stepScale(int direction);
    virtual void scaleChanged(float) {}
    void closeDocuments();
    //! The window stays valid until windowClosed returns for it.
    SecondaryWindow& openWindow(const WindowOptions& options);
    virtual void windowClosed(SecondaryWindow&) {}
    //! Sees every SDL event before RmlUi does; returning true keeps the event from RmlUi.
    virtual bool handleEvent(const SDL_Event&) { return false; }

private:
    class Sdl {
    public:
        explicit Sdl(const Rml::String& id);
        ~Sdl();
        Sdl(const Sdl&) = delete;
        Sdl& operator=(const Sdl&) = delete;

    private:
        static void setPlatformHints();
    };

    //! On Linux, writes the app's launcher and assets/icon.svg or assets/icon.png to the user's data folder, so the desktop lists the app and shows its icon on Wayland. It keeps a launcher that the user edited, and does nothing in a Flatpak, on Windows, on the web, or without an icon.
    static std::expected<void, Core::Error> installDesktopEntry(const AppIdentity& identity);
#if PLATFORM_WINDOWS
    static bool SDLCALL watchEvent(void* application, SDL_Event* event);
#endif
    static Uint64 SDLCALL wake(void* application, SDL_TimerID timer, Uint64 interval);

    double nextFrameDelay() const;
    void flushMotion();
    void dispatch(SDL_Event& event);
    void watchResize();
    void unwatchResize();
    void scheduleNextFrame();
    void scheduleWake(double seconds);
    void draw();
    void removeClosedWindows();
#if !PLATFORM_WEB
    bool zoom(const SDL_Event& event);
#endif
    //! Gives the event to the secondary window that it belongs to; false when it belongs to the main window.
    bool routeToWindow(SDL_Event& event);
#if PLATFORM_WEB
    bool routePointer(SDL_Event& event);
    SecondaryWindow* overlayAt(Rml::Vector2f point) const;
    void raise(SecondaryWindow& overlay);
#else
    SecondaryWindow* findWindow(const SDL_Event& event) const;
#endif

    Sdl sdl;
    Dispatcher dispatcher;
    NoorRHI::Device device;
    Window window;
    RmlRuntime rml;
    WindowView view;
    std::vector<std::unique_ptr<SecondaryWindow>> windows;
#if PLATFORM_WEB
    //! The overlay under the pointer, or the one that a held button keeps it in; null for the main window.
    SecondaryWindow* pointerWindow = nullptr;
    SecondaryWindow* keyWindow = nullptr;
    SecondaryWindow* draggedWindow = nullptr;
    Uint32 heldButtons = 0;
#endif
    LogRoute logRoute;
    LinkDrag linkDrag;
    FileDrop fileDrop;
    Router router;
    MessageBoxService messageBoxes;
    LogsController logs;
#ifndef NDEBUG
    std::optional<DevTools> devTools;
#endif
    bool running = true;
    bool framePending = true;
    bool statsShown = false;
    float scale = 1.0f;
    float wheelZoom = 0.0f;
    std::optional<SDL_Event> pendingMotion;
    Uint32 wakeEvent = 0;
    SDL_TimerID wakeTimer = 0;
};

}
