#pragma once

#include <functional>

#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

//! The style library, the colour scheme that the title bar switches, and the size of the whole interface.
class Look {
public:
    Look(RmlKit::UI::Model& model, std::function<void(float)> scaleChanged);
    //! Shows the scale that the app now uses, which a zoom key can change too.
    void showScale(float value);
    Look(const Look&) = delete;
    Look& operator=(const Look&) = delete;

private:
    void useStyle(const Rml::String& name);
    void useScheme(const Rml::String& name);

    RmlKit::UI::Model& model;
    Rml::String style = "substrate";
    Rml::String scheme = "system";
    std::function<void(float)> scaleChanged;
    float scale = 1.0f;
};

}
