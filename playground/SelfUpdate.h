#pragma once

#include <functional>

#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct UpdateForm {
    Rml::String url;
    Rml::String status;
    bool busy = false;
    bool installed = false;
};

//! Puts the executable at a URL in place of the running app, then starts it.
class SelfUpdate {
public:
    using Quit = std::function<void()>;

    SelfUpdate(RmlKit::UI::Model& model, Quit quit);
    SelfUpdate(const SelfUpdate&) = delete;
    SelfUpdate& operator=(const SelfUpdate&) = delete;

private:
    void onInstall();
    void onRestart();
    void show(Rml::String status);

    RmlKit::UI::Model& model;
    Quit quit;
    UpdateForm form;
};

}
