#pragma once

#include <functional>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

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
    void onOpen(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onPop(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onRaise(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onClose(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onMinimize(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onMaximize(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onFullscreen(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onButtonStyle(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onButtonSide(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);

    RmlKit::UI::Model& model;
    SDL_Window* main;
    Open open;
    WindowForm form;
    std::vector<WindowRow> rows;
    std::vector<RmlKit::UI::SecondaryWindow*> windows;
};

}
