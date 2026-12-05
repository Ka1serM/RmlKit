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

    model.on("demoAdd", [this](const int step) { onAdd(step); });
    model.on("demoGreet", [this] { onGreet(); });
    model.on("demoMessage", [this](const Rml::String& level) { onMessage(level); });
    model.on("demoStartJob", [this] { onStartJob(); });
    model.on("demoStopJob", [this] { onStopJob(); });
    model.on("demoAction", [this](const Rml::String& action) { onAction(action); });
    model.on("demoSave", [this] { onSave(); });
    model.on("demoOpenFile", [this] { onOpenFile(); });
    model.on("demoDropFile", [this](Rml::Event& event) { onDropFile(event); });
    model.on("demoMoveChip", [this](Rml::Event& event, const bool right) { onMoveChip(event, right); });
    model.on("demoPickItem", [this](Rml::Event& event, const int index) { onPickItem(event, index); });
    model.on("demoSelectAll", [this] { onSelectAll(); });
    model.on("demoRemoveItems", [this] { onRemoveItems(); });
    model.on("demoResetItems", [this] { onResetItems(); });
    model.on("demoPickCard", [this](const int index) { onPickCard(index); });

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

void Samples::onAdd(const int step) {
    demo.count += step;
    model.dirty("demo");
}

void Samples::onGreet() {
    const Rml::String name = demo.name.empty() ? Rml::String("stranger") : demo.name;
    MessageBoxService::show({.title = "Hello", .text = std::format("Hello, {}. The counter is at {}.", name, demo.count)});
}

void Samples::onMessage(const Rml::String& level) {
    if (level == "error")
        return MessageBoxService::show({MessageLevel::Error, "The file is not saved", "The disk is full. Free some space, then try again."});
    if (level == "warning")
        return MessageBoxService::show({MessageLevel::Warning, "Unsaved changes", "The document has changes that are not saved."});
    MessageBoxService::show({MessageLevel::Info, "All done", "The export finished without a problem."});
}

//! The job runs on a worker thread. It hands each update to the UI thread with Dispatcher::postUi, which owns the model.
void Samples::onStartJob() {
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

void Samples::onStopJob() {
    if (!demo.working)
        return;
    demo.working = false;
    ++job;
    model.report(ReportLevel::Warning, "playground", std::format("The job stopped at {}%.", demo.percent));
    model.dirty("demo");
}

void Samples::onAction(const Rml::String& action) {
    demo.open.clear();
    demo.action = action;
    model.dirty("demo");
}

void Samples::onSave() {
    ++demo.saves;
    model.dirty("demo");
}

void Samples::onOpenFile() {
    static constexpr RmlKit::UI::FileFilter filters[] = {{"Images", "png;jpg;svg"}, {"Text", "txt;md"}};
    RmlKit::UI::FileDialog::openFile(window, filters, {}, [this](const std::filesystem::path& path) {
        demo.file = path.string();
        model.dirty("demo");
    });
}

void Samples::onDropFile(Rml::Event& event) {
    demo.dropped = event.GetParameter<Rml::String>("path", "");
    model.dirty("demo");
}

void Samples::onMoveChip(Rml::Event& event, const bool right) {
    const Rml::Element* dragged = static_cast<Rml::Element*>(event.GetParameter<void*>("drag_element", nullptr));
    if (!dragged || !dragged->HasAttribute("chip"))
        return;
    const int chip = dragged->GetAttribute<int>("chip", -1);
    if (chip < 0 || chip >= static_cast<int>(chips.size()))
        fatal(std::format("demoMoveChip: the box has {} chips, not a chip {}", chips.size(), chip));
    chips[static_cast<std::size_t>(chip)].right = right;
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

void Samples::onPickItem(Rml::Event& event, const int index) {
    if (index < 0 || index >= static_cast<int>(items.size()))
        fatal(std::format("demoPickItem: the list has {} rows, not a row {}", items.size(), index));
    selection.click(titlesOf(items), static_cast<std::size_t>(index), RmlKit::UI::listClickOf(event));
    showSelection();
}

void Samples::onSelectAll() {
    selection.selectAll(titlesOf(items));
    showSelection();
}

void Samples::onRemoveItems() {
    std::erase_if(items, [this](const ListItem& item) { return selection.contains(item.title); });
    selection.clear();
    showSelection();
}

void Samples::onResetItems() {
    fillItems();
    showSelection();
}

void Samples::onPickCard(const int index) {
    if (index < 0 || index >= cardCount)
        fatal(std::format("demoPickCard: the grid has {} cards, not a card {}", cardCount, index));
    demo.pickedCard = index;
    model.dirty("demo");
}

}
