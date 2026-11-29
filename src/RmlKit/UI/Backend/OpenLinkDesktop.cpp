#include "RmlKit/UI/Backend/OpenLink.h"

#include <format>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_misc.h>

namespace RmlKit::UI {

std::expected<void, Core::Error> openLink(const Rml::String& address) {
    if (!SDL_OpenURL(address.c_str()))
        return Core::fail("link.open", std::format("{}: {}", address, SDL_GetError()));
    return {};
}

}
