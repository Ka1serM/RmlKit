#pragma once

#include <functional>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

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
    void onStyle(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onScheme(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onScale(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onNext(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void apply();

    RmlKit::UI::Model& model;
    Rml::String style = "substrate";
    Rml::String scheme = "system";
    std::function<void(float)> scaleChanged;
    float scale = 1.0f;
};

}
