#include "RmlKit/UI/Backend/FileDrop.h"

#include <RmlUi/Core/Context.h>

namespace RmlKit::UI {

FileDrop::FileDrop(Rml::Context& context, SDL_Window* window) : context(context), window(window) {
    registerBrowserDrop(this);
}

FileDrop::~FileDrop() {
    registerBrowserDrop(nullptr);
}

void FileDrop::handle(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_DROP_POSITION:
        hover(targetAt(event.drop.x, event.drop.y));
        return;
    case SDL_EVENT_DROP_FILE:
        drop(event.drop.x, event.drop.y, event.drop.data);
        return;
    case SDL_EVENT_DROP_COMPLETE:
        complete();
        return;
    default:
        return;
    }
}

void FileDrop::drop(const float x, const float y, const char* path) {
    Rml::Element* target = targetAt(x, y);
    if (!target)
        return;
    const Rml::Dictionary parameters{{"path", Rml::Variant(Rml::String(path))}};
    target->DispatchEvent("filedrop", parameters);
}

void FileDrop::complete() {
    hover(nullptr);
}

Rml::Element* FileDrop::targetAt(const float x, const float y) const {
    const float density = SDL_GetWindowPixelDensity(window);
    for (Rml::Element* element = context.GetElementAtPoint({x * density, y * density}); element; element = element->GetParentNode())
        if (element->IsClassSet("file-drop"))
            return element;
    return nullptr;
}

void FileDrop::hover(Rml::Element* target) {
    if (hovered.get() == target)
        return;
    if (hovered)
        hovered->SetClass("file-over", false);
    hovered = target ? target->GetObserverPtr() : Rml::ObserverPtr<Rml::Element>();
    if (target)
        target->SetClass("file-over", true);
}

}
