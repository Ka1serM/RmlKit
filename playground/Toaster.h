#pragma once

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

//! The toasts in the corner of the main window. The sheet gives each one its life as an animation, and its end removes it.
class Toaster final : private Rml::EventListener {
public:
    Toaster(RmlKit::UI::Model& model, Rml::Context& context);
    Toaster(const Toaster&) = delete;
    Toaster& operator=(const Toaster&) = delete;

    void show(const Rml::String& level, const Rml::String& title, const Rml::String& message);

private:
    void ProcessEvent(Rml::Event& event) override;
    void onToast(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void arrange(Rml::Element& list);
    void leave(Rml::Element& slot);
    void remove(Rml::Element& slot);

    Rml::Context& context;
};

}
