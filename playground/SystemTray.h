#pragma once

#include <RmlUi/Core/Types.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/UI/Backend/Tray.h"
#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct TrayForm {
    bool shown = false;
    bool closeToTray = true;
    bool autostart = false;
    int badge = 0;
};

//! The icon in the system tray: closing the main window hides it there while the tray shows, and the app can start with the system.
class SystemTray {
public:
    SystemTray(RmlKit::UI::Model& model, SDL_Window* main, Rml::String appId);
    SystemTray(const SystemTray&) = delete;
    SystemTray& operator=(const SystemTray&) = delete;

    bool hideOnClose();

private:
    void onShow();
    void onBadge(int step);
    void onAutostart();
    void setBadge(int count);
    void showWindow();
    void report(const RmlKit::Core::Error& error);

    RmlKit::UI::Model& model;
    SDL_Window* main;
    Rml::String appId;
    RmlKit::UI::Tray tray;
    TrayForm form;
};

}
