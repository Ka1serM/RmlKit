#include "Samples.h"

#include <chrono>
#include <filesystem>
#include <format>
#include <stop_token>
#include <thread>
#include <utility>

#include <RmlUi/Core/Element.h>

#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Backend/FileDialog.h"
#include "RmlKit/UI/Backend/MessageBoxService.h"

namespace Playground {

using RmlKit::UI::Dispatcher;
using RmlKit::UI::fatal;
using RmlKit::UI::MessageBoxService;
using RmlKit::UI::MessageLevel;
using RmlKit::UI::Model;
using RmlKit::UI::ReportLevel;

Samples::Samples(Model& model, SDL_Window* window)
    : model(model), window(window), chips{{"Alpha"}, {"Beta"}, {"Gamma"}, {"Delta", true}},
      grid(model, "cardsViewport", "cards", cards, {.minItemWidth = 180, .heightPerWidth = 0, .fixedHeight = 72, .headerHeight = 0, .gap = 12}) {
    demo.platform = platform;
    fillItems();
    model.bindData([this](Rml::DataModelConstructor& constructor) { bind(constructor); });

    model.bindEvent("demoAdd", &Samples::onAdd, this);
    model.bindEvent("demoGreet", &Samples::onGreet, this);
    model.bindEvent("demoMessage", &Samples::onMessage, this);
    model.bindEvent("demoStartJob", &Samples::onStartJob, this);
    model.bindEvent("demoStopJob", &Samples::onStopJob, this);
    model.bindEvent("demoAction", &Samples::onAction, this);
    model.bindEvent("demoSave", &Samples::onSave, this);
    model.bindEvent("demoOpenFile", &Samples::onOpenFile, this);
    model.bindEvent("demoDropFile", &Samples::onDropFile, this);
    model.bindEvent("demoMoveChip", &Samples::onMoveChip, this);
    model.bindEvent("demoPickItem", &Samples::onPickItem, this);
    model.bindEvent("demoSelectAll", &Samples::onSelectAll, this);
    model.bindEvent("demoRemoveItems", &Samples::onRemoveItems, this);
    model.bindEvent("demoResetItems", &Samples::onResetItems, this);
    model.bindEvent("demoPickCard", &Samples::onPickCard, this);

    std::vector<Card> all;
    all.reserve(cardCount);
    for (int index = 0; index < cardCount; ++index)
        all.push_back({index, std::format("Item {}", index + 1)});
    std::vector<RmlKit::UI::GridSection<Card>> sections;
    sections.push_back({.items = std::move(all)});
    grid.setSections(std::move(sections));
}

void Samples::bind(Rml::DataModelConstructor& constructor) {
    auto fields = constructor.RegisterStruct<Demo>();
    fields.RegisterMember("platform", &Demo::platform);
    fields.RegisterMember("count", &Demo::count);
    fields.RegisterMember("name", &Demo::name);
    fields.RegisterMember("notes", &Demo::notes);
    fields.RegisterMember("secret", &Demo::secret);
    fields.RegisterMember("working", &Demo::working);
    fields.RegisterMember("percent", &Demo::percent);
    fields.RegisterMember("wifi", &Demo::wifi);
    fields.RegisterMember("bluetooth", &Demo::bluetooth);
    fields.RegisterMember("terms", &Demo::terms);
    fields.RegisterMember("plan", &Demo::plan);
    fields.RegisterMember("density", &Demo::density);
    fields.RegisterMember("fruit", &Demo::fruit);
    fields.RegisterMember("volume", &Demo::volume);
    fields.RegisterMember("color", &Demo::color);
    fields.RegisterMember("tab", &Demo::tab);
    fields.RegisterMember("open", &Demo::open);
    fields.RegisterMember("framework", &Demo::framework);
    fields.RegisterMember("accordion", &Demo::accordion);
    fields.RegisterMember("dashboard", &Demo::dashboard);
    fields.RegisterMember("code", &Demo::code);
    fields.RegisterMember("bold", &Demo::bold);
    fields.RegisterMember("italic", &Demo::italic);
    fields.RegisterMember("underline", &Demo::underline);
    fields.RegisterMember("showStatus", &Demo::showStatus);
    fields.RegisterMember("showPanel", &Demo::showPanel);
    fields.RegisterMember("quantity", &Demo::quantity);
    fields.RegisterMember("action", &Demo::action);
    fields.RegisterMember("saves", &Demo::saves);
    fields.RegisterMember("file", &Demo::file);
    fields.RegisterMember("dropped", &Demo::dropped);
    fields.RegisterMember("selected", &Demo::selected);
    fields.RegisterMember("pickedCard", &Demo::pickedCard);
    constructor.Bind("demo", &demo);
    constructor.Bind("frameworks", &frameworks);

    auto item = constructor.RegisterStruct<ListItem>();
    item.RegisterMember("title", &ListItem::title);
    item.RegisterMember("detail", &ListItem::detail);
    item.RegisterMember("selected", &ListItem::selected);
    constructor.RegisterArray<std::vector<ListItem>>();
    constructor.Bind("items", &items);

    auto chip = constructor.RegisterStruct<Chip>();
    chip.RegisterMember("title", &Chip::title);
    chip.RegisterMember("right", &Chip::right);
    constructor.RegisterArray<std::vector<Chip>>();
    constructor.Bind("chips", &chips);

    auto card = constructor.RegisterStruct<Card>();
    card.RegisterMember("index", &Card::index);
    card.RegisterMember("title", &Card::title);
    constructor.RegisterArray<std::vector<Card>>();
    RmlKit::UI::registerGridTypes<Card>(constructor);
    constructor.Bind("cards", &cards);
}

void Samples::onAdd(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("demoAdd takes one argument: the step");
    demo.count += arguments[0].Get<int>();
    model.dirty("demo");
}

void Samples::onGreet(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoGreet");
    const Rml::String name = demo.name.empty() ? Rml::String("stranger") : demo.name;
    MessageBoxService::show({.title = "Hello", .text = std::format("Hello, {}. The counter is at {}.", name, demo.count)});
}

void Samples::onMessage(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("demoMessage takes one argument: the level");
    const Rml::String level = arguments[0].Get<Rml::String>();
    if (level == "error")
        return MessageBoxService::show({MessageLevel::Error, "The file is not saved", "The disk is full. Free some space, then try again."});
    if (level == "warning")
        return MessageBoxService::show({MessageLevel::Warning, "Unsaved changes", "The document has changes that are not saved."});
    MessageBoxService::show({MessageLevel::Info, "All done", "The export finished without a problem."});
}

//! The job runs on a worker thread. It hands each update to the UI thread with Dispatcher::postUi, which owns the model.
void Samples::onStartJob(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoStartJob");
    if (demo.working)
        return;
    demo.working = true;
    demo.percent = 0;
    model.dirty("demo");
    const int id = ++job;
    Dispatcher::run([this, id](const std::stop_token stop) {
        for (int percent = 1; percent <= 100; ++percent) {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            if (stop.stop_requested() || id != job.load())
                return;
            Dispatcher::postUi([this, id, percent] {
                if (id != job.load())
                    return;
                demo.percent = percent;
                if (percent == 100) {
                    demo.working = false;
                    model.report(ReportLevel::Done, "playground", "The job finished.");
                }
                model.dirty("demo");
            });
        }
    });
}

void Samples::onStopJob(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoStopJob");
    if (!demo.working)
        return;
    demo.working = false;
    ++job;
    model.report(ReportLevel::Warning, "playground", std::format("The job stopped at {}%.", demo.percent));
    model.dirty("demo");
}

void Samples::onAction(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("demoAction takes one argument: the action");
    demo.open.clear();
    demo.action = arguments[0].Get<Rml::String>();
    model.dirty("demo");
}

void Samples::onSave(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoSave");
    ++demo.saves;
    model.dirty("demo");
}

void Samples::onOpenFile(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoOpenFile");
    static constexpr RmlKit::UI::FileFilter filters[] = {{"Images", "png;jpg;svg"}, {"Text", "txt;md"}};
    RmlKit::UI::FileDialog::openFile(window, filters, {}, [this](const std::filesystem::path& path) {
        demo.file = path.string();
        model.dirty("demo");
    });
}

void Samples::onDropFile(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoDropFile");
    demo.dropped = event.GetParameter<Rml::String>("path", "");
    model.dirty("demo");
}

void Samples::onMoveChip(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("demoMoveChip takes one argument: true for the right box");
    const Rml::Element* dragged = static_cast<Rml::Element*>(event.GetParameter<void*>("drag_element", nullptr));
    if (!dragged || !dragged->HasAttribute("chip"))
        return;
    chips[Model::indexOf(Rml::Variant(dragged->GetAttribute<int>("chip", -1)), "demoMoveChip")].right = arguments[0].Get<bool>();
    model.dirty("chips");
}

void Samples::fillItems() {
    items.clear();
    for (const auto& [title, detail] :
         {std::pair{"Ada Lovelace", "Analytical engine"}, std::pair{"Alan Turing", "Computability"}, std::pair{"Barbara Liskov", "Data abstraction"},
          std::pair{"Donald Knuth", "Typesetting"}, std::pair{"Edsger Dijkstra", "Shortest paths"}, std::pair{"Grace Hopper", "Compilers"},
          std::pair{"John McCarthy", "Lisp"}, std::pair{"Margaret Hamilton", "Flight software"}})
        items.push_back({title, detail});
}

void Samples::showSelection() {
    for (ListItem& item : items)
        item.selected = selection.contains(item.title);
    demo.selected = static_cast<int>(selection.size());
    model.dirty("items");
    model.dirty("demo");
}

namespace {

std::vector<Rml::String> titlesOf(const std::vector<ListItem>& items) {
    std::vector<Rml::String> titles;
    titles.reserve(items.size());
    for (const ListItem& item : items)
        titles.push_back(item.title);
    return titles;
}

}

void Samples::onPickItem(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    const std::size_t index = Model::indexArgument(arguments, "demoPickItem", items.size());
    selection.click(titlesOf(items), index, RmlKit::UI::listClickOf(event));
    showSelection();
}

void Samples::onSelectAll(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoSelectAll");
    selection.selectAll(titlesOf(items));
    showSelection();
}

void Samples::onRemoveItems(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoRemoveItems");
    std::erase_if(items, [this](const ListItem& item) { return selection.contains(item.title); });
    selection.clear();
    showSelection();
}

void Samples::onResetItems(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "demoResetItems");
    fillItems();
    showSelection();
}

void Samples::onPickCard(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    demo.pickedCard = static_cast<int>(Model::indexArgument(arguments, "demoPickCard", cardCount));
    model.dirty("demo");
}

}
