#pragma once

#include <functional>
#include <optional>

#include <RmlUi/Core/Context.h>
#include <RmlUi_Platform_SDL.h>
#include <SDL3/SDL_events.h>

#include "RmlKit/UI/Backend/DragClone.h"
#include "RmlKit/UI/Backend/FrameStats.h"
#include "RmlKit/UI/Backend/Hotkeys.h"
#include "RmlKit/UI/Backend/Pinch.h"
#include "RmlKit/UI/Backend/TextMenu.h"
#include "RmlKit/UI/Backend/TextSelection.h"
#include "RmlKit/UI/Backend/Tooltip.h"
#include "RmlKit/UI/Backend/Window.h"
#include "RmlKit/UI/Backend/WindowChrome.h"
#include "RmlKit/UI/Models/Model.h"

namespace RmlKit::UI {

class WindowView {
public:
    WindowView(Window& window, const Rml::String& name, bool textSelection, std::move_only_function<void()> close);
    WindowView(const WindowView&) = delete;
    WindowView& operator=(const WindowView&) = delete;

    Window& getWindow() { return window; }
    Rml::Context& getContext() { return *context; }
    Model& getModel() { return model; }
    Hotkeys& getHotkeys() { return hotkeys; }

    //! An overlay view has its own size in pixels; otherwise the view fills its window.
    void setOverlaySize(Rml::Vector2i size) {
        overlaySize = size;
        showMaximized();
    }
    bool isTitleBarAt(float x, float y) const { return chrome.isTitleBarAt(x, y); }

    //! Multiplies the display scale, so every dp size in the view grows or shrinks; it applies on the next frame.
    void setScale(float value) { scale = value; }

    //! The frame statistics, which draw over the window's documents.
    void setStatsShown(bool shown);
    bool areStatsShown() const { return stats.has_value(); }
    //! The context of the frame statistics; null while they are hidden.
    Rml::Context* getStatsContext() { return stats ? &stats->getContext() : nullptr; }
    //! Takes the costs of the frame that the window just drew into the statistics.
    void recordFrame();

    double nextFrameDelay() const;
    void handle(SDL_Event& event);
    //! Lays out the next frame; false when the window cannot draw now.
    bool prepare();
    void draw();

private:
    void update();
    void showMaximized();
    void refreshArrivedTextures();

    Window& window;
    TextInputMethodEditor_SDL textInput;
    ContextPointer context;
    Model model;
    WindowChrome chrome;
    Tooltip tooltip;
    DragClone dragClone;
    Hotkeys hotkeys;
    Pinch pinch;
    std::optional<TextSelection> textSelection;
    TextMenu textMenu;
    std::move_only_function<void()> close;
    Uint64 lastUpdateNs = 0;
    std::optional<Rml::Vector2i> overlaySize;
    float scale = 1.0f;
    std::optional<FrameStats> stats;
    FrameSample sample;
};

}
