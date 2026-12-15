#include "RmlKit/UI/Backend/WindowView.h"

#include <algorithm>
#include <array>
#include <limits>
#include <unordered_set>
#include <utility>

#include <RmlUi/Core/ElementDocument.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

namespace RmlKit::UI {

namespace {

//! The modifiers when the key went down; SDL_GetModState gives them at the end of the frame, after a quick Ctrl+A is already up.
int modifiersOf(const SDL_KeyboardEvent& key) {
    int modifiers = 0;
    if (key.mod & SDL_KMOD_CTRL)
        modifiers |= Rml::Input::KM_CTRL;
    if (key.mod & SDL_KMOD_SHIFT)
        modifiers |= Rml::Input::KM_SHIFT;
    if (key.mod & SDL_KMOD_ALT)
        modifiers |= Rml::Input::KM_ALT;
    if (key.mod & SDL_KMOD_NUM)
        modifiers |= Rml::Input::KM_NUMLOCK;
    if (key.mod & SDL_KMOD_CAPS)
        modifiers |= Rml::Input::KM_CAPSLOCK;
    return modifiers;
}

//! SDL gives the shifted key, "A" with Caps Lock or Shift, but RmlUi knows only the lowercase letters.
Rml::Input::KeyIdentifier keyOf(const SDL_KeyboardEvent& key) {
    const SDL_Keycode code = key.key >= 'A' && key.key <= 'Z' ? key.key + ('a' - 'A') : key.key;
    return RmlSDL::ConvertKey(static_cast<int>(code));
}

bool changesValues(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        return true;
    case SDL_EVENT_MOUSE_MOTION:
        return event.motion.state != 0;
    default:
        return false;
    }
}

}

WindowView::WindowView(Window& window, const Rml::String& name, const bool textSelection, std::move_only_function<void()> close)
    : window(window), context(window.openContext(name, textInput)), model(*context), chrome(*context, model, window.getNative(), textSelection,
                                                                                            [this] {
                                                                                                this->close();
                                                                                            }),
      tooltip(*context), dragClone(*context), hotkeys(*context), pinch(*context),
      textSelection(textSelection ? std::make_optional<TextSelection>(*context) : std::nullopt),
      textMenu(*context, this->textSelection ? &*this->textSelection : nullptr), close(std::move(close)) {
    showMaximized();
}

double WindowView::nextFrameDelay() const {
    if (!window.drawable())
        return std::numeric_limits<double>::infinity();
    const double delay = stats ? std::min(context->GetNextUpdateDelay(), stats->nextFrameDelay()) : context->GetNextUpdateDelay();
    return std::min(delay - static_cast<double>(SDL_GetTicksNS() - lastUpdateNs) / SDL_NS_PER_SECOND, window.getRenderer().nextReleaseDelay());
}

void WindowView::setStatsShown(const bool shown) {
    if (shown == stats.has_value())
        return;
    window.getRenderer().setTimed(shown);
    window.getRenderer().takeCounts();
    if (shown)
        stats.emplace(window);
    else
        stats.reset();
}

void WindowView::recordFrame() {
    if (!stats)
        return;
    sample.timing = window.getTiming();
    sample.gpu = window.getRenderer().getGpuMilliseconds();
    sample.counts = window.getRenderer().takeCounts();
    stats->add(sample);
}

void WindowView::handle(SDL_Event& event) {
    chrome.handle(event);
    if (pinch.handle(event))
        return;
    switch (event.type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return close();
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        showMaximized();
        break;
    case SDL_EVENT_TEXT_EDITING:
        return textInput.HandleEdit(event.edit);
    case SDL_EVENT_KEY_DOWN:
        context->ProcessKeyDown(keyOf(event.key), modifiersOf(event.key));
        if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER)
            context->ProcessTextInput('\n');
        break;
    case SDL_EVENT_KEY_UP:
        context->ProcessKeyUp(keyOf(event.key), modifiersOf(event.key));
        break;
    default:
        RmlSDL::InputEventHandler(context.get(), window.getNative(), event);
    }
    if (changesValues(event))
        model.refreshShared();
}

bool WindowView::prepare() {
    if (!window.drawable())
        return false;
    const Rml::Vector2i size = overlaySize.value_or(window.pixelSize());
    context->SetDimensions(size);
    //! The display scale is read each frame, so a move to another monitor or a browser zoom lays out the view again.
    context->SetDensityIndependentPixelRatio(SDL_GetWindowDisplayScale(window.getNative()) * scale);
    sample.start = SDL_GetTicksNS();
    sample.size = size;
    update();
    sample.update = static_cast<double>(SDL_GetTicksNS() - sample.start) / SDL_NS_PER_MS;
    if (stats)
        stats->prepare(size);
    return true;
}

void WindowView::draw() {
    if (!prepare())
        return;
    if (!stats) {
        const Window::Layer layer{*context, {}};
        window.render({&layer, 1});
        return;
    }
    const std::array<Window::Layer, 2> layers{{{*context, {}}, {stats->getContext(), {}}}};
    window.render(layers);
    recordFrame();
}

void WindowView::update() {
    //! An RmlUi layout can change the data model, so the extra updates lay out that change before the frame draws.
    constexpr int maxExtraUpdates = 2;
    model.takeChanged();
    lastUpdateNs = SDL_GetTicksNS();
    refreshArrivedTextures();
    context->Update();
    for (int extra = 0; extra < maxExtraUpdates && model.takeChanged(); ++extra)
        context->Update();
}

void WindowView::showMaximized() {
    context->ActivateTheme("window-maximized", !overlaySize && window.maximized());
}

void WindowView::refreshArrivedTextures() {
    const std::unordered_set<Rml::String> arrived = window.getRenderer().takeArrivedSources();
    if (arrived.empty())
        return;
    Rml::ElementList images;
    for (int i = 0; i < context->GetNumDocuments(); ++i)
        context->GetDocument(i)->GetElementsByTagName(images, "img");
    //! RmlUi does not lay out an image again when its texture arrives; setting the same src does.
    for (Rml::Element* const image : images) {
        const Rml::String source = image->GetAttribute<Rml::String>("src", "");
        if (arrived.contains(source))
            image->SetAttribute("src", source);
    }
}

}
