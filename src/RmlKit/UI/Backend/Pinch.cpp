#include "RmlKit/UI/Backend/Pinch.h"

#include <algorithm>

#include <RmlUi/Core/Dictionary.h>
#include <RmlUi/Core/Element.h>

namespace RmlKit::UI {

Rml::Vector2f Pinch::positionOf(const SDL_TouchFingerEvent& finger) const {
    return Rml::Vector2f{finger.x, finger.y} * Rml::Vector2f{context.GetDimensions()};
}

void Pinch::move() {
    const Rml::Vector2f middle = (fingers[0].position + fingers[1].position) * 0.5f;
    const float distance = (fingers[1].position - fingers[0].position).Magnitude();
    const float last = spread.value_or(distance);
    spread = distance;
    if (last <= 0.0f || distance == last)
        return;
    Rml::Element* target = context.GetElementAtPoint(middle);
    if (!target)
        return;
    target->DispatchEvent("pinch", Rml::Dictionary{{"scale", Rml::Variant(distance / last)}, {"mouse_x", Rml::Variant(middle.x)}, {"mouse_y", Rml::Variant(middle.y)}});
}

bool Pinch::handle(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN:
        fingers.push_back({event.tfinger.fingerID, positionOf(event.tfinger)});
        if (fingers.size() < 2)
            return false;
        spread.reset();
        move();
        return true;
    case SDL_EVENT_FINGER_MOTION: {
        const auto found = std::ranges::find(fingers, event.tfinger.fingerID, &Finger::id);
        if (found == fingers.end())
            return false;
        found->position = positionOf(event.tfinger);
        if (fingers.size() < 2)
            return false;
        move();
        return true;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        const auto found = std::ranges::find(fingers, event.tfinger.fingerID, &Finger::id);
        if (found == fingers.end())
            return false;
        const bool first = found == fingers.begin();
        const bool pinching = fingers.size() >= 2;
        fingers.erase(found);
        spread.reset();
        return pinching && !first;
    }
    case SDL_EVENT_MOUSE_MOTION:
        return event.motion.which == SDL_TOUCH_MOUSEID && fingers.size() >= 2;
    default:
        return false;
    }
}

}
