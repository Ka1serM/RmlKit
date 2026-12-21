#include "RmlKit/UI/Backend/UiTools.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/UI/Backend/Application.h"

namespace RmlKit::UI {

struct Surface {
    Rml::Context* context;
    SDL_Window* window;
};

class UiTools {
public:
    static SDL_Window* mainWindow(Application& application) { return application.getWindow(); }

    static std::vector<Surface> surfaces(Application& application) {
        std::vector<Surface> result{{&application.getContext(), application.getWindow()}};
        for (const std::unique_ptr<SecondaryWindow>& secondary : application.windows)
            if (secondary->isOpen())
                result.push_back({&secondary->getContext(), secondary->getNative()});
        return result;
    }

    static void wait(Application& application, std::move_only_function<bool()> done) { application.waits.push_back(std::move(done)); }

    static void capture(Application& application, Window::CaptureDone done) {
        application.window.capture(std::move(done));
        application.framePending = true;
    }
};

namespace {

using nlohmann::json;

struct Found {
    Rml::Element* element;
    Surface surface;
};

struct Pointer {
    SDL_WindowID window;
    Rml::Vector2f point;
};

class HeldModifiers {
public:
    explicit HeldModifiers(const SDL_Keymod modifiers) : previous(SDL_GetModState()) { SDL_SetModState(modifiers); }
    ~HeldModifiers() { SDL_SetModState(previous); }
    HeldModifiers(const HeldModifiers&) = delete;
    HeldModifiers& operator=(const HeldModifiers&) = delete;

private:
    SDL_Keymod previous;
};

const json locatorProperties = {
    {"selector", {{"type", "string"}, {"description", "A CSS selector, for example #save, .nav-item or button"}}},
    {"text", {{"type", "string"}, {"description", "Keeps only the elements whose text contains this"}}},
    {"index", {{"type", "integer"}, {"description", "Which of the matching visible elements, from 0"}}},
};

const json modifiersProperty = {{"type", "array"}, {"items", {{"type", "string"}, {"enum", {"ctrl", "shift", "alt", "meta"}}}}};

json schema(json properties, json required) {
    return {{"type", "object"}, {"properties", std::move(properties)}, {"required", std::move(required)}};
}

json locatorSchema(const json& more = json::object()) {
    json properties = locatorProperties;
    properties.update(more);
    return schema(std::move(properties), {"selector"});
}

std::string collapsed(const std::string_view text) {
    std::string result;
    for (const char character : text) {
        const bool space = character == ' ' || character == '\n' || character == '\t' || character == '\r';
        if (!space)
            result += character;
        else if (!result.empty() && result.back() != ' ')
            result += ' ';
    }
    if (!result.empty() && result.back() == ' ')
        result.pop_back();
    return result;
}

void appendText(Rml::Element& element, std::string& text, const bool deep) {
    for (int index = 0; index < element.GetNumChildren(); ++index) {
        Rml::Element& child = *element.GetChild(index);
        if (child.GetTagName() == "#text")
            text += static_cast<Rml::ElementText&>(child).GetText() + " ";
        else if (deep && child.IsVisible())
            appendText(child, text, true);
    }
}

std::string textOf(Rml::Element& element, const bool deep) {
    std::string text;
    appendText(element, text, deep);
    return collapsed(text);
}

std::string label(Rml::Element& element) {
    std::string result = element.GetTagName();
    if (!element.GetId().empty())
        result += "#" + element.GetId();
    if (const std::string classes = collapsed(element.GetClassNames()); !classes.empty())
        result += "." + classes;
    std::ranges::replace(result, ' ', '.');
    return result;
}

void writeTree(Rml::Element& element, const int depth, std::string& out) {
    if (!element.IsVisible() || element.GetTagName() == "#text")
        return;
    const Rml::Vector2f offset = element.GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f size = element.GetBox().GetSize(Rml::BoxArea::Border);
    out += std::format("{:{}}{}", "", depth * 2, label(element));
    if (const std::string text = textOf(element, false); !text.empty())
        out += std::format(" \"{}\"", text);
    out += std::format(" [{},{} {}x{}]", std::lround(offset.x), std::lround(offset.y), std::lround(size.x), std::lround(size.y));
    if (const Rml::Variant* value = element.GetAttribute("value"))
        out += std::format(" value=\"{}\"", value->Get<Rml::String>());
    for (const char* flag : {"checked", "disabled", "selected"})
        if (element.HasAttribute(flag))
            out += std::format(" {}", flag);
    out += '\n';
    for (int index = 0; index < element.GetNumChildren(); ++index)
        writeTree(*element.GetChild(index), depth + 1, out);
}

std::vector<Found> findAll(Application& application, const std::string& selector, const std::string& text) {
    std::vector<Found> found;
    for (const Surface& surface : UiTools::surfaces(application)) {
        surface.context->Update();
        for (int index = 0; index < surface.context->GetNumDocuments(); ++index) {
            Rml::ElementDocument& document = *surface.context->GetDocument(index);
            if (!document.IsVisible())
                continue;
            Rml::ElementList elements;
            document.QuerySelectorAll(elements, selector);
            for (Rml::Element* element : elements)
                if (element->IsVisible(true) && (text.empty() || textOf(*element, true).contains(text)))
                    found.push_back({element, surface});
        }
    }
    return found;
}

std::expected<Found, std::string> locate(Application& application, const json& arguments) {
    const std::vector<Found> found = findAll(application, arguments["selector"], arguments.value("text", ""));
    const int index = arguments.value("index", 0);
    if (found.empty())
        return std::unexpected(std::format("No visible element matches {}", arguments.dump()));
    if (index < 0 || index >= std::ssize(found))
        return std::unexpected(std::format("{} elements match, so the index {} is out of range", found.size(), index));
    return found[index];
}

//! The window point where the element draws a point of its layout box: Newton steps invert Element::Project, exactly in one step for 2D transforms.
Rml::Vector2f drawnAt(const Rml::Element& element, const Rml::Vector2f local) {
    const auto project = [&element](Rml::Vector2f point) {
        return element.Project(point) ? std::optional(point) : std::nullopt;
    };
    Rml::Vector2f window = local;
    for (int step = 0; step < 4; ++step) {
        const std::optional<Rml::Vector2f> at = project(window);
        const std::optional<Rml::Vector2f> right = project(window + Rml::Vector2f(1.0f, 0.0f));
        const std::optional<Rml::Vector2f> down = project(window + Rml::Vector2f(0.0f, 1.0f));
        if (!at || !right || !down)
            break;
        const Rml::Vector2f column0 = *right - *at;
        const Rml::Vector2f column1 = *down - *at;
        const float determinant = column0.x * column1.y - column1.x * column0.y;
        if (std::abs(determinant) < 1e-6f)
            break;
        const Rml::Vector2f error = local - *at;
        const Rml::Vector2f delta((column1.y * error.x - column1.x * error.y) / determinant, (column0.x * error.y - column0.y * error.x) / determinant);
        window += delta;
        if (std::abs(delta.x) + std::abs(delta.y) < 0.01f)
            break;
    }
    return window;
}

//! The center of the element in window coordinates, where it is drawn after its transforms, once the element scrolls into view.
std::expected<Pointer, std::string> pointerOn(const Found& found) {
    Rml::Element& element = *found.element;
    element.ScrollIntoView({Rml::ScrollAlignment::Nearest, Rml::ScrollAlignment::Nearest});
    found.surface.context->Update();
    const Rml::Vector2f center = drawnAt(element, element.GetAbsoluteOffset(Rml::BoxArea::Border) + element.GetBox().GetSize(Rml::BoxArea::Border) * 0.5f);
    Rml::Element* hit = found.surface.context->GetElementAtPoint(center);
    if (!hit)
        return std::unexpected(std::format("{} has no area on the screen", label(element)));
    if (hit != &element && !element.Contains(hit))
        return std::unexpected(std::format("{} is under {}", label(element), label(*hit)));
    return Pointer{SDL_GetWindowID(found.surface.window), center / SDL_GetWindowPixelDensity(found.surface.window)};
}

std::expected<Pointer, std::string> locatePointer(Application& application, const json& arguments) {
    return locate(application, arguments).and_then(pointerOn);
}

SDL_Keymod modifiersOf(const json& names) {
    SDL_Keymod modifiers = SDL_KMOD_NONE;
    for (const json& name : names)
        if (name == "ctrl")
            modifiers |= SDL_KMOD_LCTRL;
        else if (name == "shift")
            modifiers |= SDL_KMOD_LSHIFT;
        else if (name == "alt")
            modifiers |= SDL_KMOD_LALT;
        else
            modifiers |= SDL_KMOD_LGUI;
    return modifiers;
}

Uint8 buttonOf(const json& arguments) {
    const std::string name = arguments.value("button", "left");
    if (name == "right")
        return SDL_BUTTON_RIGHT;
    if (name == "middle")
        return SDL_BUTTON_MIDDLE;
    return SDL_BUTTON_LEFT;
}

void move(Application& application, const Pointer& pointer, const Rml::Vector2f delta, const SDL_MouseButtonFlags held) {
    SDL_Event event{};
    event.motion.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.timestamp = SDL_GetTicksNS();
    event.motion.windowID = pointer.window;
    event.motion.state = held;
    event.motion.x = pointer.point.x;
    event.motion.y = pointer.point.y;
    event.motion.xrel = delta.x;
    event.motion.yrel = delta.y;
    application.handle(event);
}

void press(Application& application, const Pointer& pointer, const Uint8 button, const bool down, const Uint8 clicks) {
    SDL_Event event{};
    event.button.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.timestamp = SDL_GetTicksNS();
    event.button.windowID = pointer.window;
    event.button.button = button;
    event.button.down = down;
    event.button.clicks = clicks;
    event.button.x = pointer.point.x;
    event.button.y = pointer.point.y;
    application.handle(event);
}

SDL_WindowID keyWindow(Application& application) {
    SDL_Window* focus = SDL_GetKeyboardFocus();
    return SDL_GetWindowID(focus ? focus : UiTools::mainWindow(application));
}

Tool snapshotTool(Application& application) {
    return {"ui_snapshot",
            "Lists the visible elements of every window as an indented tree: tag#id.classes, their own text, [x,y width x height] in "
            "pixels, and the value, checked and disabled state. With a selector, lists only the matching elements and what they hold.",
            schema({{"selector", locatorProperties["selector"]}, {"text", locatorProperties["text"]}}, json::array()),
            [&application](const json& arguments, const Tool::Reply& reply) {
                std::string out;
                if (arguments.contains("selector")) {
                    for (const Found& found : findAll(application, arguments["selector"], arguments.value("text", "")))
                        writeTree(*found.element, 0, out);
                    return reply(toolText(out.empty() ? "No visible element matches" : out));
                }
                for (const Surface& surface : UiTools::surfaces(application)) {
                    surface.context->Update();
                    out += std::format("window {}\n", surface.context->GetName());
                    for (int index = 0; index < surface.context->GetNumDocuments(); ++index)
                        writeTree(*surface.context->GetDocument(index), 1, out);
                }
                reply(toolText(out));
            }};
}

Tool clickTool(Application& application) {
    return {"ui_click", "Moves the pointer to the center of the element and clicks it. It fails when another element covers that point.",
            locatorSchema({{"button", {{"type", "string"}, {"enum", {"left", "right", "middle"}}}},
                           {"count", {{"type", "integer"}, {"description", "2 for a double click"}}},
                           {"modifiers", modifiersProperty}}),
            [&application](const json& arguments, const Tool::Reply& reply) {
                const auto pointer = locatePointer(application, arguments);
                if (!pointer)
                    return reply(toolError(pointer.error()));
                const HeldModifiers held(modifiersOf(arguments.value("modifiers", json::array())));
                const Uint8 button = buttonOf(arguments);
                const int count = arguments.value("count", 1);
                move(application, *pointer, {}, 0);
                for (int click = 1; click <= count; ++click) {
                    press(application, *pointer, button, true, Uint8(click));
                    press(application, *pointer, button, false, Uint8(click));
                }
                reply(toolText("Clicked"));
            }};
}

Tool hoverTool(Application& application) {
    return {"ui_hover", "Moves the pointer to the center of the element.", locatorSchema(), [&application](const json& arguments, const Tool::Reply& reply) {
                const auto pointer = locatePointer(application, arguments);
                if (!pointer)
                    return reply(toolError(pointer.error()));
                move(application, *pointer, {}, 0);
                reply(toolText("Hovered"));
            }};
}

Tool dragTool(Application& application) {
    return {"ui_drag", "Presses a button on the center of the element, moves the pointer by dx and dy pixels in steps, and releases the button.",
            locatorSchema({{"dx", {{"type", "number"}}},
                           {"dy", {{"type", "number"}}},
                           {"button", {{"type", "string"}, {"enum", {"left", "right", "middle"}}}},
                           {"modifiers", modifiersProperty}}),
            [&application](const json& arguments, const Tool::Reply& reply) {
                auto pointer = locatePointer(application, arguments);
                if (!pointer)
                    return reply(toolError(pointer.error()));
                const HeldModifiers held(modifiersOf(arguments.value("modifiers", json::array())));
                const Uint8 button = buttonOf(arguments);
                constexpr int steps = 10;
                const float density = SDL_GetWindowPixelDensity(SDL_GetWindowFromID(pointer->window));
                const Rml::Vector2f step = Rml::Vector2f(arguments.value("dx", 0.0f), arguments.value("dy", 0.0f)) / (density * steps);
                move(application, *pointer, {}, 0);
                press(application, *pointer, button, true, 1);
                for (int index = 0; index < steps; ++index) {
                    pointer->point += step;
                    move(application, *pointer, step, SDL_BUTTON_MASK(button));
                }
                press(application, *pointer, button, false, 1);
                reply(toolText("Dragged"));
            }};
}

Tool scrollTool(Application& application) {
    return {"ui_scroll", "Turns the mouse wheel over the element; a positive dy scrolls down by that many notches.",
            locatorSchema({{"dy", {{"type", "number"}}}}), [&application](const json& arguments, const Tool::Reply& reply) {
                const auto pointer = locatePointer(application, arguments);
                if (!pointer)
                    return reply(toolError(pointer.error()));
                move(application, *pointer, {}, 0);
                SDL_Event event{};
                event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
                event.wheel.timestamp = SDL_GetTicksNS();
                event.wheel.windowID = pointer->window;
                event.wheel.y = -arguments.value("dy", 1.0f);
                event.wheel.mouse_x = pointer->point.x;
                event.wheel.mouse_y = pointer->point.y;
                application.handle(event);
                reply(toolText("Scrolled"));
            }};
}

Tool typeTool(Application& application) {
    return {"ui_type", "Types the text into the focused element; click a field first to focus it.", schema({{"text", {{"type", "string"}}}}, {"text"}),
            [&application](const json& arguments, const Tool::Reply& reply) {
                const std::string text = arguments["text"];
                SDL_Event event{};
                event.text.type = SDL_EVENT_TEXT_INPUT;
                event.text.timestamp = SDL_GetTicksNS();
                event.text.windowID = keyWindow(application);
                event.text.text = text.c_str();
                application.handle(event);
                reply(toolText("Typed"));
            }};
}

Tool keyTool(Application& application) {
    return {"ui_key",
            "Presses a key with modifiers, for example Return, Escape, Tab, F5, W or Ctrl+Shift+S, in the window with the keyboard focus. "
            "down and up hold a key across other calls, as for the W key of a fly camera.",
            schema({{"key", {{"type", "string"}, {"description", "Modifiers and an SDL key name, joined with +"}}},
                    {"action", {{"type", "string"}, {"enum", {"press", "down", "up"}}}}},
                   {"key"}),
            [&application](const json& arguments, const Tool::Reply& reply) {
                std::string_view rest = arguments["key"].get_ref<const std::string&>();
                json modifiers = json::array();
                for (std::size_t plus = rest.find('+'); plus != std::string_view::npos && plus + 1 < rest.size(); plus = rest.find('+')) {
                    std::string name(rest.substr(0, plus));
                    for (char& character : name)
                        character = char(std::tolower(static_cast<unsigned char>(character)));
                    if (name != "ctrl" && name != "shift" && name != "alt" && name != "meta")
                        return reply(toolError(std::format("{} is not a modifier", name)));
                    modifiers.push_back(name);
                    rest.remove_prefix(plus + 1);
                }
                const SDL_Keycode key = SDL_GetKeyFromName(std::string(rest).c_str());
                if (key == SDLK_UNKNOWN)
                    return reply(toolError(std::format("{} is not an SDL key name", rest)));
                const SDL_Keymod modifierState = modifiersOf(modifiers);
                const HeldModifiers held(modifierState);
                const std::string action = arguments.value("action", "press");
                SDL_Event event{};
                event.key.timestamp = SDL_GetTicksNS();
                event.key.windowID = keyWindow(application);
                event.key.key = key;
                event.key.scancode = SDL_GetScancodeFromKey(key, nullptr);
                event.key.mod = modifierState;
                for (const bool down : {true, false}) {
                    if ((down && action == "up") || (!down && action == "down"))
                        continue;
                    event.key.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                    event.key.down = down;
                    application.handle(event);
                }
                reply(toolText("Pressed"));
            }};
}

Tool waitTool(Application& application) {
    return {"ui_wait",
            "Waits until a visible element matches, or with gone until none matches, for at most timeout milliseconds. Without a "
            "selector, it waits the whole timeout.",
            schema({{"selector", locatorProperties["selector"]},
                    {"text", locatorProperties["text"]},
                    {"gone", {{"type", "boolean"}}},
                    {"timeout", {{"type", "integer"}, {"description", "Milliseconds, 5000 by default"}}}},
                   json::array()),
            [&application](const json& arguments, const Tool::Reply& reply) {
                const Uint64 timeout = arguments.value("timeout", 5000);
                const Uint64 deadline = SDL_GetTicks() + timeout;
                UiTools::wait(application, [&application, arguments, deadline, timeout, reply] {
                    const bool watched = arguments.contains("selector");
                    if (watched && findAll(application, arguments["selector"], arguments.value("text", "")).empty() == arguments.value("gone", false)) {
                        reply(toolText("Done"));
                        return true;
                    }
                    if (SDL_GetTicks() < deadline)
                        return false;
                    reply(watched ? toolError(std::format("The wait for {} timed out after {} ms", arguments.dump(), timeout)) : toolText("Waited"));
                    return true;
                });
            }};
}

Tool screenshotTool(Application& application) {
    return {"ui_screenshot", "Gives the next frame of the main window as a PNG image.", schema(json::object(), json::array()),
            [&application](const json&, const Tool::Reply& reply) {
                UiTools::capture(application, [reply](std::expected<std::vector<std::byte>, Core::Error> png) {
                    reply(png ? toolImage(*png) : toolError(png.error().message));
                });
            }};
}

}

std::vector<Tool> uiTools(Application& application) {
    return {snapshotTool(application), clickTool(application), hoverTool(application), dragTool(application),      scrollTool(application),
            typeTool(application),     keyTool(application),   waitTool(application),  screenshotTool(application)};
}

}
