#pragma once

#include <optional>
#include <vector>

#include <RmlUi/Core/Context.h>
#include <SDL3/SDL_events.h>

namespace RmlKit::UI {

//! Turns two fingers into "pinch" events with scale, mouse_x and mouse_y at the element under their middle; RmlUi gets no finger after the first and no move while two are down.
class Pinch {
public:
    explicit Pinch(Rml::Context& context) : context(context) {}

    //! True when the event belongs to the pinch, so RmlUi must not get it.
    bool handle(const SDL_Event& event);

private:
    struct Finger {
        SDL_FingerID id;
        Rml::Vector2f position;
    };

    Rml::Vector2f positionOf(const SDL_TouchFingerEvent& finger) const;
    void move();

    Rml::Context& context;
    std::vector<Finger> fingers;
    std::optional<float> spread;
};

}
