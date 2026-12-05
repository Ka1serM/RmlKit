#pragma once

#include <optional>

#include <SDL3/SDL_events.h>

#if !PLATFORM_WEB
#include "RmlKit/UI/Backend/SourceWatcher.h"
#endif

namespace Rml {
class Context;
}

namespace RmlKit::UI {

class Router;

class DevTools {
public:
    DevTools(Rml::Context& context, Router& router);
    ~DevTools();
    DevTools(const DevTools&) = delete;
    DevTools& operator=(const DevTools&) = delete;

    bool handle(const SDL_Event& event);

private:
    void reload();

    Rml::Context& context;
    Router& router;
    bool initialised = false;
#if !PLATFORM_WEB
    std::optional<SourceWatcher> sources;
#endif
};

}
