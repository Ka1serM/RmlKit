#include "RmlKit/UI/Backend/Application.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <emscripten/emscripten.h>

#include "RmlKit/UI/Backend/Hotkeys.h"
#include "RmlKit/UI/Backend/Styles.h"

namespace RmlKit::UI {

namespace {

//! The exports for web/shell.html reach the app through this; a page runs one app.
Application* webApplication = nullptr;

int textFieldKind(const Rml::Element& field) {
    if (field.HasAttribute("disabled") || field.HasAttribute("readonly"))
        return 0;
    if (field.GetTagName() == "textarea")
        return 3;
    const Rml::String type = field.GetAttribute<Rml::String>("type", "text");
    if (type == "password")
        return 2;
    return type == "number" ? 4 : 1;
}

EM_JS(void, sendPageColours, (const char* background, const char* text), { Module.rmlkitSetPageColours(UTF8ToString(background), UTF8ToString(text)); });

std::string hex(const Rml::Colourb colour) {
    return std::format("#{:02x}{:02x}{:02x}", colour.red, colour.green, colour.blue);
}

//! A key or a text from outside SDL needs a frame, and an SDL event wakes the loop for it.
void wakeLoop() {
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    SDL_PushEvent(&event);
}

Rml::Vector2f pointerPosition(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        return {event.motion.x, event.motion.y};
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return {event.button.x, event.button.y};
    default:
        return {event.wheel.mouse_x, event.wheel.mouse_y};
    }
}

void movePointer(SDL_Event& event, const Rml::Vector2f offset) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        event.motion.x += offset.x;
        event.motion.y += offset.y;
        return;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        event.button.x += offset.x;
        event.button.y += offset.y;
        return;
    default:
        event.wheel.mouse_x += offset.x;
        event.wheel.mouse_y += offset.y;
    }
}

}

void Application::Sdl::setPlatformHints() {
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_KEYBOARD_ELEMENT, "#canvas");
}

void Application::startPlatform() {
    webApplication = this;
}

void Application::stopPlatform() {
    webApplication = nullptr;
}

int Application::touchTextField(const Rml::Vector2f point) {
    Rml::Vector2f pixel = point * SDL_GetWindowPixelDensity(window.getNative());
    SecondaryWindow* overlay = overlayAt(pixel);
    Rml::Context& context = overlay ? overlay->getContext() : getContext();
    if (overlay)
        pixel -= Rml::Vector2f(overlay->getArea().Position());
    for (const Rml::Element* element = context.GetElementAtPoint(pixel); element; element = element->GetParentNode())
        if (isTextField(element)) {
            keyWindow = overlay;
            return textFieldKind(*element);
        }
    return 0;
}

void Application::typeText(const char* text) {
    Rml::Context& context = keyWindow ? keyWindow->getContext() : getContext();
    context.ProcessTextInput(text);
    wakeLoop();
}

void Application::typeKey(const std::string_view hotkey) {
    const std::optional<Hotkey> pressed = parseHotkey(hotkey);
    if (!pressed)
        return;
    Rml::Context& context = keyWindow ? keyWindow->getContext() : getContext();
    context.ProcessKeyDown(pressed->key, pressed->modifiers);
    //! The RmlUi backend for SDL also types Enter as a line break, which ends a single-line field with a change event.
    if (pressed->key == Rml::Input::KI_RETURN)
        context.ProcessTextInput('\n');
    context.ProcessKeyUp(pressed->key, pressed->modifiers);
    wakeLoop();
}

void Application::scheduleNextFrame() {}

SecondaryWindow& Application::openWindow(const WindowOptions& options) {
    framePending = true;
    SecondaryWindow& overlay = *windows.emplace_back(std::make_unique<SecondaryWindow>(window, options));
    overlay.getView().setScale(scale);
    keyWindow = &overlay;
    return overlay;
}

SecondaryWindow* Application::overlayAt(const Rml::Vector2f point) const {
    const Rml::Vector2i pixel{static_cast<int>(std::floor(point.x)), static_cast<int>(std::floor(point.y))};
    for (auto overlay = windows.rbegin(); overlay != windows.rend(); ++overlay)
        if ((*overlay)->isOpen() && (*overlay)->getArea().Contains(pixel))
            return overlay->get();
    return nullptr;
}

void Application::raise(SecondaryWindow& overlay) {
    const auto found = std::ranges::find_if(windows, [&](const std::unique_ptr<SecondaryWindow>& secondary) {
        return secondary.get() == &overlay;
    });
    std::rotate(found, found + 1, windows.end());
}

bool Application::routePointer(SDL_Event& event) {
    const float density = SDL_GetWindowPixelDensity(window.getNative());
    if (heldButtons == 0) {
        SecondaryWindow* hovered = overlayAt(pointerPosition(event) * density);
        if (hovered != pointerWindow) {
            Rml::Context& left = pointerWindow ? pointerWindow->getContext() : getContext();
            left.ProcessMouseLeave();
            pointerWindow = hovered;
        }
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        heldButtons |= SDL_BUTTON_MASK(event.button.button);
    else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        heldButtons &= ~SDL_BUTTON_MASK(event.button.button);
    if (!pointerWindow) {
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
            keyWindow = nullptr;
        return false;
    }

    SecondaryWindow& overlay = *pointerWindow;
    if (event.type == SDL_EVENT_MOUSE_MOTION && draggedWindow == &overlay) {
        overlay.move({static_cast<int>(std::lround(event.motion.xrel * density)), static_cast<int>(std::lround(event.motion.yrel * density))});
        framePending = true;
        return true;
    }
    movePointer(event, Rml::Vector2f(overlay.getArea().Position()) / -density);
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        keyWindow = &overlay;
        raise(overlay);
        if (event.button.button == SDL_BUTTON_LEFT && overlay.getView().isTitleBarAt(event.button.x, event.button.y))
            draggedWindow = &overlay;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && heldButtons == 0)
        draggedWindow = nullptr;
    overlay.getView().handle(event);
    return true;
}

bool Application::routeToWindow(SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        return routePointer(event);
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
        if (!keyWindow)
            return false;
        keyWindow->getView().handle(event);
        return true;
    default:
        return false;
    }
}

//! The page takes the colours of the app's document, so it shows them before the first frame and on the next visit.
void Application::showPageColours() {
    Rml::Context& context = getContext();
    for (int index = 0; index < context.GetNumDocuments(); ++index) {
        const Rml::ElementDocument& document = *context.GetDocument(index);
        const Rml::Colourb background = document.GetComputedValues().background_color();
        if (!document.IsVisible() || background.alpha == 0)
            continue;
        sendPageColours(hex(background).c_str(), hex(document.GetComputedValues().color()).c_str());
        pageColoursLight = Styles::isLight();
        return;
    }
}

void Application::draw() {
    if (!view.prepare())
        return;
    if (pageColoursLight != Styles::isLight())
        showPageColours();
    std::vector<Window::Layer> layers;
    layers.reserve(windows.size() + 1);
    layers.push_back({getContext(), {}});
    for (const std::unique_ptr<SecondaryWindow>& secondary : windows) {
        secondary->move({});
        if (secondary->getView().prepare())
            layers.push_back({secondary->getContext(), secondary->getArea().Position()});
    }
    if (Rml::Context* stats = view.getStatsContext())
        layers.push_back({*stats, {}});
    window.render(layers);
    view.recordFrame();
}

}

extern "C" EMSCRIPTEN_KEEPALIVE int rmlkit_touch_text_field(const float x, const float y) {
    return RmlKit::UI::webApplication ? RmlKit::UI::webApplication->touchTextField({x, y}) : 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE void rmlkit_keyboard_text(const char* text) {
    if (RmlKit::UI::webApplication && *text != '\0')
        RmlKit::UI::webApplication->typeText(text);
}

extern "C" EMSCRIPTEN_KEEPALIVE void rmlkit_keyboard_key(const char* hotkey) {
    if (RmlKit::UI::webApplication)
        RmlKit::UI::webApplication->typeKey(hotkey);
}
