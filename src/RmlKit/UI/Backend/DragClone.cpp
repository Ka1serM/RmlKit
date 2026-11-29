#include "RmlKit/UI/Backend/DragClone.h"

#include <format>

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Event.h>

namespace RmlKit::UI {

DragClone::DragClone(Rml::Context& context) : context(context) {
    context.AddEventListener("dragstart", this, true);
    context.AddEventListener("dragend", this, true);
}

DragClone::~DragClone() {
    context.RemoveEventListener("dragstart", this, true);
    context.RemoveEventListener("dragend", this, true);
}

void DragClone::ProcessEvent(Rml::Event& event) {
    if (event == Rml::EventId::Dragend)
        return release();
    Rml::Element* element = event.GetTargetElement();
    if (!element || element->GetComputedValues().drag() != Rml::Style::Drag::Clone)
        return;
    release();
    held = element;
    element->SetPseudoClass("dragged", true);
    const Rml::ComputedValues& computed = element->GetComputedValues();
    const Rml::Colourb colour = computed.color();
    const auto pin = [&](const Rml::String& name, const Rml::String& value) {
        if (element->GetLocalProperty(name))
            return;
        element->SetProperty(name, value);
        pinned.push_back(name);
    };
    pin("box-sizing", "border-box");
    pin("width", std::format("{}px", element->GetBox().GetSize(Rml::BoxArea::Border).x));
    pin("font-size", std::format("{}px", computed.font_size()));
    pin("line-height", std::format("{}px", computed.line_height().value));
    pin("color", std::format("rgba({},{},{},{})", colour.red, colour.green, colour.blue, colour.alpha));
}

void DragClone::release() {
    if (!held)
        return;
    held->SetPseudoClass("dragged", false);
    for (const Rml::String& name : pinned)
        held->RemoveProperty(name);
    held = nullptr;
    pinned.clear();
}

}
