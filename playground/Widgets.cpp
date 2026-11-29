#include "Widgets.h"

#include <algorithm>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Input.h>

namespace Playground {

using RmlKit::UI::Model;

Widgets::Widgets(Model& model, Rml::Context& context) : model(model), context(context) {
    context.AddEventListener("keydown", this, true);
    fillCode();
    model.bindData([this](Rml::DataModelConstructor& constructor) { bind(constructor); });
    model.bindEvent("widgetCode", &Widgets::onCode, this);
    model.bindEvent("widgetTagRemove", &Widgets::onTagRemove, this);
    model.bindEvent("widgetSend", &Widgets::onSend, this);
}

Widgets::~Widgets() {
    context.RemoveEventListener("keydown", this, true);
}

void Widgets::bind(Rml::DataModelConstructor& constructor) {
    auto message = constructor.RegisterStruct<ChatMessage>();
    message.RegisterMember("mine", &ChatMessage::mine);
    message.RegisterMember("text", &ChatMessage::text);
    constructor.RegisterArray<std::vector<ChatMessage>>();
    auto month = constructor.RegisterStruct<ChartMonth>();
    month.RegisterMember("name", &ChartMonth::name);
    month.RegisterMember("desktop", &ChartMonth::desktop);
    month.RegisterMember("mobile", &ChartMonth::mobile);
    constructor.RegisterArray<std::vector<ChartMonth>>();
    auto fields = constructor.RegisterStruct<WidgetModel>();
    fields.RegisterMember("code", &WidgetModel::code);
    fields.RegisterMember("codeSlots", &WidgetModel::codeSlots);
    fields.RegisterMember("tags", &WidgetModel::tags);
    fields.RegisterMember("tag", &WidgetModel::tag);
    fields.RegisterMember("stars", &WidgetModel::stars);
    fields.RegisterMember("rating", &WidgetModel::rating);
    fields.RegisterMember("hovered", &WidgetModel::hovered);
    fields.RegisterMember("slide", &WidgetModel::slide);
    fields.RegisterMember("step", &WidgetModel::step);
    fields.RegisterMember("page", &WidgetModel::page);
    fields.RegisterMember("goal", &WidgetModel::goal);
    fields.RegisterMember("codeSize", &WidgetModel::codeSize);
    fields.RegisterMember("contextX", &WidgetModel::contextX);
    fields.RegisterMember("contextY", &WidgetModel::contextY);
    fields.RegisterMember("collapsed", &WidgetModel::collapsed);
    fields.RegisterMember("group", &WidgetModel::group);
    fields.RegisterMember("wrap", &WidgetModel::wrap);
    fields.RegisterMember("alignment", &WidgetModel::alignment);
    fields.RegisterMember("draft", &WidgetModel::draft);
    fields.RegisterMember("messages", &WidgetModel::messages);
    fields.RegisterMember("months", &WidgetModel::months);
    constructor.Bind("widgets", &widgets);
}

void Widgets::fillCode() {
    std::erase_if(widgets.code, [](const char c) { return c < '0' || c > '9'; });
    widgets.code.resize(std::min(widgets.code.size(), codeLength));
    widgets.codeSlots.assign(codeLength, "");
    for (std::size_t at = 0; at < widgets.code.size(); ++at)
        widgets.codeSlots[at] = widgets.code.substr(at, 1);
    widgets.codeSize = static_cast<int>(widgets.code.size());
    model.dirty("widgets");
}

void Widgets::onCode(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "widgetCode");
    //! data-value stores the text after this event runs, so the event carries the newer text.
    widgets.code = event.GetParameter<Rml::String>("value", widgets.code);
    fillCode();
}

void Widgets::ProcessEvent(Rml::Event& event) {
    const Rml::Element* field = event.GetTargetElement();
    if (!field || !field->GetParentNode() || !field->GetParentNode()->IsClassSet("tags"))
        return;
    const int key = event.GetParameter<int>("key_identifier", Rml::Input::KI_UNKNOWN);
    if (key == Rml::Input::KI_BACK && widgets.tag.empty() && !widgets.tags.empty()) {
        widgets.tags.pop_back();
    } else if (key == Rml::Input::KI_RETURN || key == Rml::Input::KI_NUMPADENTER) {
        event.StopPropagation();
        if (!widgets.tag.empty() && !std::ranges::contains(widgets.tags, widgets.tag))
            widgets.tags.push_back(widgets.tag);
        widgets.tag.clear();
    } else {
        return;
    }
    model.dirty("widgets");
}

void Widgets::onTagRemove(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    widgets.tags.erase(widgets.tags.begin() + static_cast<std::ptrdiff_t>(Model::indexArgument(arguments, "widgetTagRemove", widgets.tags.size())));
    model.dirty("widgets");
}

void Widgets::onSend(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "widgetSend");
    if (widgets.draft.empty())
        return;
    widgets.messages.push_back({true, widgets.draft});
    widgets.draft.clear();
    model.dirty("widgets");
}

}
