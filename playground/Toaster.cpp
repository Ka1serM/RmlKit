#include "Toaster.h"

#include <format>

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/StringUtilities.h>

#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

namespace {

constexpr int visibleToasts = 3;

Rml::String iconOf(const Rml::String& level) {
    if (level == "success")
        return "circle-check";
    if (level == "warning")
        return "triangle-alert";
    if (level == "error")
        return "circle-x";
    return "info";
}

}

Toaster::Toaster(RmlKit::UI::Model& model, Rml::Context& context) : context(context) {
    model.bindEvent("toast", &Toaster::onToast, this);
}

void Toaster::show(const Rml::String& level, const Rml::String& title, const Rml::String& message) {
    Rml::Element* list = context.GetDocument("main")->GetElementById("toasts");
    const Rml::String icon = level == "default" ? Rml::String() : std::format("<svg src=\"/UI/RmlKit/Icons/icon-{}.svg\"/>", iconOf(level));
    Rml::Factory::InstanceElementText(
        list,
        std::format(
            "<div class=\"pg-toast\"><div class=\"toast {}\">{}<div class=\"toast-text\"><p class=\"toast-title\">{}</p><p class=\"toast-message\">{}</p></div>"
            "<button class=\"button small pg-toast-close\"><span>Close</span></button></div></div>",
            level, icon, Rml::StringUtilities::EncodeRml(title), Rml::StringUtilities::EncodeRml(message)));
    Rml::Element& slot = *list->GetLastChild();
    slot.AddEventListener(Rml::EventId::Animationend, this);
    slot.AddEventListener(Rml::EventId::Click, this);
    arrange(*list);
}

void Toaster::arrange(Rml::Element& list) {
    const int count = list.GetNumChildren();
    for (int index = 0; index < count; ++index) {
        const int depth = count - 1 - index;
        Rml::Element& slot = *list.GetChild(index);
        slot.SetClass("second", depth == 1);
        slot.SetClass("third", depth == 2);
        slot.SetClass("gone", depth >= visibleToasts);
    }
}

void Toaster::leave(Rml::Element& slot) {
    slot.SetClass("leaving", true);
    slot.GetFirstChild()->SetClass("leaving", true);
}

void Toaster::ProcessEvent(Rml::Event& event) {
    Rml::Element& slot = *event.GetCurrentElement();
    if (event.GetId() == Rml::EventId::Click) {
        for (const Rml::Element* element = event.GetTargetElement(); element && element != &slot; element = element->GetParentNode())
            if (element->IsClassSet("pg-toast-close"))
                return leave(slot);
        return;
    }
    if (!slot.IsClassSet("leaving")) {
        if (event.GetTargetElement() == &slot)
            leave(slot);
        return;
    }
    //! The end of an animation comes from inside the update of the toast, so the toast goes once the update is over, and a second end finds it gone.
    RmlKit::UI::Dispatcher::postUi([this, slot = slot.GetObserverPtr()] {
        if (Rml::Element* element = slot.get())
            remove(*element);
    });
}

void Toaster::remove(Rml::Element& slot) {
    Rml::Element& list = *slot.GetParentNode();
    list.RemoveChild(&slot);
    arrange(list);
}

void Toaster::onToast(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 3)
        RmlKit::UI::fatal("toast takes three arguments: the level, the title and the message");
    show(arguments[0].Get<Rml::String>(), arguments[1].Get<Rml::String>(), arguments[2].Get<Rml::String>());
}

}
