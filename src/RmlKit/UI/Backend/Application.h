#pragma once

#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Rpc/Client.h"
#include "RmlKit/UI/Backend/DevTools.h"
#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Backend/FileDrop.h"
#include "RmlKit/UI/Backend/LinkDrag.h"
#include "RmlKit/UI/Backend/LogRoute.h"
#include "RmlKit/UI/Backend/McpServer.h"
#include "RmlKit/UI/Backend/MessageBoxService.h"
#include "RmlKit/UI/Backend/RmlRuntime.h"
#include "RmlKit/UI/Backend/Router.h"
#include "RmlKit/UI/Backend/SecondaryWindow.h"
#include "RmlKit/UI/Backend/Tool.h"
#include "RmlKit/UI/Backend/Window.h"
#include "RmlKit/UI/Backend/WindowView.h"
#include "RmlKit/UI/Controllers/LogsController.h"
#include "RmlKit/UI/Controllers/SideNavController.h"
#include "RmlKit/UI/Models/Model.h"
#include "RmlKit/UI/Models/Scope.h"
#include "RmlKit/UI/Models/State.h"

namespace RmlKit::UI {

//! The id names the app to the desktop: the Wayland app id, and the name of the Linux launcher, which shows the comment and lies in the categories.
struct AppIdentity {
    Rml::String id;
    Rml::String comment;
    Rml::String categories;
    //! The WebSocket URL of the app's server, for example "ws://127.0.0.1:9080". On the web, a path such as "/rpc" goes to the host of the page.
    Rml::String server;
    //! Set by an app with a Tray: SDL draws its menu with GTK 3, which cannot share a process with GTK 4, so RmlKit draws the GNOME window buttons.
    bool tray = false;
};

//! The user of the app's server, as the views read it: session.loggedIn and session.user.
struct SessionView {
    bool loggedIn = false;
    Rml::String user;

    bool operator==(const SessionView&) const = default;
};

class Application {
public:
    explicit Application(const AppIdentity& identity, const WindowOptions& options = {});
    virtual ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    //! An app that needs more of the GPU than the WebGPU defaults hides this with its own needs; run<App> asks the browser for them before the app starts.
    static constexpr NoorRHI::DeviceNeeds deviceNeeds{};

    //! Opens UI/Documents/main.rml and shows the view in the URL, or the view home.
    virtual std::expected<void, Core::Error> startup() {
        router.open();
        router.showUrlView();
        return {};
    }
    virtual std::expected<void, Core::Error> shutdown() { return {}; }

    void handle(const SDL_Event& event);
    bool iterate();
    void stopJobs() { dispatcher.stopJobs(); }
#if PLATFORM_WEB
    //! web/shell.html asks this in a touch, as a phone opens its keyboard only then: 0 no field, 1 text, 2 password, 3 several lines, 4 number.
    int touchTextField(Rml::Vector2f point);
    //! The text and the keys of the phone keyboard go to the window of the touched field.
    void typeText(const char* text);
    void typeKey(std::string_view hotkey);
#endif

protected:
    Model& getModel() { return view.getModel(); }
    //! The user that logged in on the server; an Effect or a Derived that reads it runs again at login and logout.
    const SessionView& session() const { return sessionState(); }
    //! Binds a data event of the views, for example data-event-click="add()".
    template <typename Handler>
    void on(const Rml::String& name, Handler handler) {
        getModel().on(name, std::move(handler));
    }
    //! Binds a data event to a member function of the app: on("add", &App::add).
    template <std::derived_from<Application> Owner, typename... Parameters>
    void on(const Rml::String& name, void (Owner::*method)(Parameters...)) {
        getModel().on(name, [owner = static_cast<Owner*>(this), method](Parameters... arguments) {
            (owner->*method)(std::forward<Parameters>(arguments)...);
        });
    }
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
    //! Scales every dp size in every window, also later ones, where 1 is the display's size; Ctrl with the wheel, Plus, Minus or 0 steps it.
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
    //! The close button of the title bar and the close request of the desktop for the main window; quits unless an app hides this.
    virtual void closeRequested() { quit(); }
    void quit() { running = false; }
    //! Gives a tool to the MCP server that --mcp=<port> starts, next to the ui_ tools of RmlKit.
    void addTool(Tool tool) { tools.push_back(std::move(tool)); }

private:
    friend class Scope;
    friend class UiTools;

    class Sdl {
    public:
        explicit Sdl(const AppIdentity& identity);
        ~Sdl();
        Sdl(const Sdl&) = delete;
        Sdl& operator=(const Sdl&) = delete;

    private:
        static void setPlatformHints();
    };

    //! On Linux, writes the launcher and assets/icon.svg or icon.png to the user's data folder; it keeps a launcher that the user edited.
    static std::expected<void, Core::Error> installDesktopEntry(const AppIdentity& identity);
#if PLATFORM_WINDOWS
    static bool SDLCALL watchEvent(void* application, SDL_Event* event);
#endif
    static Uint64 SDLCALL wake(void* application, SDL_TimerID timer, Uint64 interval);

    double nextFrameDelay() const;
    void flushMotion();
    void dispatch(SDL_Event& event);
    void startPlatform();
    void stopPlatform();
    void scheduleNextFrame();
    void scheduleWake(double seconds);
    void draw();
    void removeClosedWindows();
    void showSession();
#if !PLATFORM_WEB
    bool zoom(const SDL_Event& event);
#endif
    //! Gives the event to the secondary window that it belongs to; false when it belongs to the main window.
    bool routeToWindow(SDL_Event& event);
#if PLATFORM_WEB
    void showPageColours();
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
    std::optional<bool> pageColoursLight;
#endif
    LogRoute logRoute;
    LinkDrag linkDrag;
    FileDrop fileDrop;
    Router router;
    MessageBoxService messageBoxes;
    LogsController logs;
    SideNavController sideNav;
#ifndef NDEBUG
    std::optional<DevTools> devTools;
#endif
    State<SessionView> sessionState{view.getModel(), "session"};
    bool running = true;
    bool framePending = true;
    bool statsShown = false;
    float scale = 1.0f;
    float wheelZoom = 0.0f;
    std::optional<SDL_Event> pendingMotion;
    Uint32 wakeEvent = 0;
    SDL_TimerID wakeTimer = 0;
    std::unique_ptr<Rpc::Client> server;
    std::vector<Tool> tools;
    //! Each runs once a frame, and at least every 50 ms, until it returns true.
    std::vector<std::move_only_function<bool()>> waits;
#if !PLATFORM_WEB
    std::unique_ptr<McpServer> mcp;
#endif
};

}
