#pragma once

#include <deque>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/TextInputHandler.h>
#include <RmlUi/Core/Types.h>
#include <SDL3/SDL_stdinc.h>

#include "RmlKit/UI/Backend/Renderer.h"
#include "RmlKit/UI/Backend/Window.h"

namespace Rml {
class Element;
}

namespace RmlKit::UI {

//! What one frame of a window cost.
struct FrameSample {
    Uint64 start = 0;
    //! RmlUi updates the data models, the styles and the layout.
    double update = 0.0;
    FrameTiming timing;
    double gpu = 0.0;
    RenderCounts counts;
    Rml::Vector2i size;
};

//! The frame statistics of a window, which a context of their own draws over the window's documents.
class FrameStats {
public:
    explicit FrameStats(Window& window);
    FrameStats(const FrameStats&) = delete;
    FrameStats& operator=(const FrameStats&) = delete;

    Rml::Context& getContext() { return *context; }
    double nextFrameDelay() const { return context->GetNextUpdateDelay(); }
    void add(const FrameSample& sample);
    //! Writes the numbers again when they are due and lays the panel out for a window of size pixels.
    void prepare(Rml::Vector2i size);

private:
    void write();

    Rml::TextInputHandler textInput;
    ContextPointer context;
    Rml::Element* text = nullptr;
    std::deque<FrameSample> samples;
    Uint64 written = 0;
};

}
