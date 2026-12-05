#pragma once

#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Models/Model.h"
#include "Toaster.h"

namespace Playground {

//! The examples of a page, <demo-block> of UI/Components, which show their own source next to the result.
class Pages {
public:
    Pages(RmlKit::UI::Model& model, Toaster& toaster);
    Pages(const Pages&) = delete;
    Pages& operator=(const Pages&) = delete;

private:
    void onShow(Rml::Event& event, bool code);
    void onCopy(Rml::Event& event);

    Toaster& toaster;
};

}
