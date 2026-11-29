#pragma once

#include <concepts>
#include <memory>

#include <SDL3/SDL_init.h>

#include "RmlKit/UI/Backend/Application.h"

namespace RmlKit::UI {

int enterMainCallbacks(int argc, char** argv, const NoorRHI::DeviceNeeds& needs, SDL_AppInit_func init);
SDL_AppResult startApplication(void** state, std::unique_ptr<Application> app);

//! The app's main returns run<App>(argc, argv), and SDL's main callbacks drive App.
template <std::derived_from<Application> App>
int run(int argc, char** argv) {
    return enterMainCallbacks(argc, argv, App::deviceNeeds, [](void** state, int, char**) { return startApplication(state, std::make_unique<App>()); });
}

}
