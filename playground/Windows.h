#pragma once

#include <functional>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Backend/SecondaryWindow.h"
#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct WindowRow {
    Rml::String title;
};

struct WindowForm {
    Rml::String title = "Second window";
    int width = 520;
    int height = 420;
    bool child = false;
};

//! The secondary windows. Each one shares the model of the app, so every window shows the same values.
class Windows {
public:
    using Open = std::function<RmlKit::UI::SecondaryWindow&(const RmlKit::UI::WindowOptions&)>;

    Windows(RmlKit::UI::Model& model, SDL_Window* main, Open open);
    Windows(const Windows&) = delete;
    Windows& operator=(const Windows&) = delete;

    void closed(const RmlKit::UI::SecondaryWindow& window);

private:
    void show(const RmlKit::UI::WindowOptions& options, const Rml::String& content);
    void onOpen();
    void onPop(const Rml::String& view, const Rml::String& title);
    RmlKit::UI::SecondaryWindow& windowAt(const char* event, int index) const;
    void onRaise(int index);
    void onClose(int index);
    void onMinimize();
    void onMaximize();
    void onFullscreen();
    void onButtonStyle(const Rml::String& style);
    void onButtonSide();

    RmlKit::UI::Model& model;
    SDL_Window* main;
    Open open;
    WindowForm form;
    std::vector<WindowRow> rows;
    std::vector<RmlKit::UI::SecondaryWindow*> windows;
};

}
