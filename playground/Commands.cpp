#include "Commands.h"

#include <algorithm>

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Input.h>

namespace Playground {

using RmlKit::UI::Model;

Commands::Commands(Model& model, Rml::Context& context, Catalog& catalog) : model(model), context(context), catalog(catalog) {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto fields = constructor.RegisterStruct<CommandModel>();
        fields.RegisterMember("query", &CommandModel::query);
        fields.RegisterMember("rows", &CommandModel::rows);
        fields.RegisterMember("active", &CommandModel::active);
        fields.RegisterMember("open", &CommandModel::open);
        constructor.Bind("command", &command);
    });
    search();
    model.bindEvent("commandOpen", &Commands::onOpen, this);
    model.bindEvent("commandClose", &Commands::onClose, this);
    model.bindEvent("commandSearch", &Commands::onSearch, this);
    model.bindEvent("commandRun", &Commands::onRun, this);
    context.AddEventListener("keydown", this, true);
}

Commands::~Commands() {
    context.RemoveEventListener("keydown", this, true);
}

void Commands::open() {
    command.open = true;
    command.query.clear();
    search();
    context.GetDocument("main")->GetElementById("command-input")->Focus();
}

void Commands::close() {
    if (!command.open)
        return;
    command.open = false;
    context.GetDocument("main")->GetElementById("command-input")->Blur();
    model.dirty("command");
}

void Commands::run(const std::size_t row) {
    const Rml::String page = command.rows[row].id;
    close();
    catalog.open(page);
}

void Commands::search() {
    command.rows = catalog.matching(command.query);
    command.active = 0;
    model.dirty("command");
}

void Commands::onOpen(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "commandOpen");
    open();
}

void Commands::onClose(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "commandClose");
    close();
}

void Commands::onSearch(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "commandSearch");
    //! data-value stores the text after this event runs, so the event carries the newer text.
    command.query = event.GetParameter<Rml::String>("value", command.query);
    search();
}

void Commands::onRun(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    run(Model::indexArgument(arguments, "commandRun", command.rows.size()));
}

void Commands::ProcessEvent(Rml::Event& event) {
    Rml::Element* list = event.GetTargetElement() ? event.GetTargetElement()->Closest(".command") : nullptr;
    if (!list)
        return;
    const int last = static_cast<int>(command.rows.size()) - 1;
    int step = 0;
    switch (event.GetParameter<int>("key_identifier", Rml::Input::KI_UNKNOWN)) {
    case Rml::Input::KI_ESCAPE:
        event.StopPropagation();
        return close();
    case Rml::Input::KI_RETURN:
    case Rml::Input::KI_NUMPADENTER:
        event.StopPropagation();
        if (last >= 0)
            run(command.active);
        return;
    case Rml::Input::KI_UP:
        step = -1;
        break;
    case Rml::Input::KI_DOWN:
        step = 1;
        break;
    default:
        return;
    }
    event.StopPropagation();
    if (last < 0)
        return;
    command.active = std::clamp(command.active + step, 0, last);
    Rml::ElementList rows;
    list->QuerySelectorAll(rows, ".command-item");
    rows[command.active]->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest));
    model.dirty("command");
}

}
