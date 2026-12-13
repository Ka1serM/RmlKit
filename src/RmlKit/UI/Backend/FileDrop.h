#pragma once

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ObserverPtr.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

namespace Rml {
class Context;
}

namespace RmlKit::UI {

//! A dropped file or folder sends "filedrop" with its path to the element with the class file-drop under the pointer; the browser mounts it under /mnt/drop.
class FileDrop {
public:
    FileDrop(Rml::Context& context, SDL_Window* window);
    ~FileDrop();
    FileDrop(const FileDrop&) = delete;
    FileDrop& operator=(const FileDrop&) = delete;

    void handle(const SDL_Event& event);
    void drop(float x, float y, const char* path);
    void complete();

private:
    static void registerBrowserDrop(FileDrop* drop);
    Rml::Element* targetAt(float x, float y) const;
    void hover(Rml::Element* target);

    Rml::Context& context;
    SDL_Window* window;
    Rml::ObserverPtr<Rml::Element> hovered;
};

}
