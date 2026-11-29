#include "Catalog.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <string_view>
#include <utility>

#include <RmlUi/Core/StringUtilities.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_misc.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {
namespace {

struct Entry {
    std::string_view group;
    std::string_view id;
    std::string_view title;
    std::string_view icon;
};

constexpr Entry entries[] = {
    {"Get started", "dashboard", "Dashboard", "layout-dashboard"},
    {"Get started", "theming", "Theming", "palette"},
    {"Get started", "typography", "Typography", "type"},
    {"Get started", "html", "HTML elements", "globe"},
    {"Components", "accordion", "Accordion", "rows-3"},
    {"Components", "alert", "Alert", "triangle-alert"},
    {"Components", "ratio", "Aspect ratio", "ratio"},
    {"Components", "avatar", "Avatar", "circle-user"},
    {"Components", "badge", "Badge", "badge-check"},
    {"Components", "buttons", "Button", "mouse-pointer-click"},
    {"Components", "buttongroup", "Button group", "group"},
    {"Components", "card", "Card", "credit-card"},
    {"Components", "carousel", "Carousel", "gallery-horizontal"},
    {"Components", "chat", "Chat", "messages-square"},
    {"Components", "checkbox", "Checkbox", "square-check"},
    {"Components", "codeeditor", "Code editor", "code"},
    {"Components", "collapsible", "Collapsible", "chevrons-down-up"},
    {"Components", "color", "Color picker", "pipette"},
    {"Components", "combobox", "Combobox", "chevrons-up-down"},
    {"Components", "date", "Date picker", "calendar"},
    {"Components", "dialogs", "Dialog", "message-square"},
    {"Components", "drawer", "Drawer", "panel-bottom"},
    {"Components", "empty", "Empty", "inbox"},
    {"Components", "hovercard", "Hover card", "id-card"},
    {"Components", "inputs", "Input", "text-cursor-input"},
    {"Components", "inputgroup", "Input group", "rectangle-ellipsis"},
    {"Components", "otp", "Input OTP", "hash"},
    {"Components", "item", "Item", "rows-3"},
    {"Components", "kbd", "Kbd", "keyboard"},
    {"Components", "numberfield", "Number field", "hash"},
    {"Components", "popover", "Popover", "message-circle"},
    {"Components", "progress", "Progress", "loader-circle"},
    {"Components", "radio", "Radio group", "circle-dot"},
    {"Components", "rating", "Rating", "star"},
    {"Components", "scrollarea", "Scroll area", "scroll"},
    {"Components", "separator", "Separator", "separator-horizontal"},
    {"Components", "sheet", "Sheet", "panel-right"},
    {"Components", "skeleton", "Skeleton", "square"},
    {"Components", "slider", "Slider", "sliders-horizontal"},
    {"Components", "spinner", "Spinner", "loader-circle"},
    {"Components", "switch", "Switch", "toggle-right"},
    {"Components", "tags", "Tags input", "tag"},
    {"Components", "timeline", "Timeline", "git-commit-horizontal"},
    {"Components", "toast", "Toast", "bell"},
    {"Components", "toggle", "Toggle", "bold"},
    {"Components", "togglegroup", "Toggle group", "group"},
    {"Components", "tooltip", "Tooltip", "info"},
    {"Navigation", "breadcrumb", "Breadcrumb", "chevron-right"},
    {"Navigation", "command", "Command", "command"},
    {"Navigation", "context", "Context menu", "mouse-pointer-click"},
    {"Navigation", "menus", "Menu", "menu"},
    {"Navigation", "menubar", "Menubar", "panel-top"},
    {"Navigation", "navigationmenu", "Navigation menu", "navigation"},
    {"Navigation", "pagination", "Pagination", "ellipsis"},
    {"Navigation", "sidebarblock", "Sidebar", "panel-left"},
    {"Navigation", "stepper", "Stepper", "milestone"},
    {"Navigation", "tabs", "Tabs", "folder"},
    {"Data", "charts", "Charts", "chart-column"},
    {"Data", "table", "Data table", "table"},
    {"Data", "filetree", "File tree", "folder-tree"},
    {"Data", "kanban", "Kanban", "square-kanban"},
    {"Data", "lists", "List selection", "list-checks"},
    {"Data", "grid", "Virtual grid", "grid-3x3"},
    {"Behaviors", "drop", "Drag and drop", "hand-grab"},
    {"Behaviors", "hotkeys", "Hotkeys", "keyboard"},
    {"Behaviors", "splitter", "Splitter", "columns-2"},
    {"Windows", "windows", "Multiple windows", "app-window"},
    {"Windows", "titlebar", "Title bar buttons", "restore"},
};

}

Catalog::Catalog(RmlKit::UI::Model& model, Show show) : model(model), show(std::move(show)), pages(matching("")) {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto page = constructor.RegisterStruct<Page>();
        page.RegisterMember("id", &Page::id);
        page.RegisterMember("title", &Page::title);
        page.RegisterMember("icon", &Page::icon);
        page.RegisterMember("heading", &Page::heading);
        constructor.RegisterArray<std::vector<Page>>();
        constructor.Bind("pages", &pages);
        constructor.Bind("pageSearch", &search);
        constructor.Bind("sidebar", &sidebar);
        constructor.Bind("drawer", &drawer);
    });
    model.bindEvent("searchPages", &Catalog::onSearch, this);
    model.bindEvent("toggleSidebar", &Catalog::onToggleSidebar, this);
    model.bindEvent("toggleDrawer", &Catalog::onToggleDrawer, this);
    model.bindEvent("pickPage", &Catalog::onPickPage, this);
    model.bindEvent("openLink", &Catalog::onOpenLink, this);
    model.bindEvent("pageStep", &Catalog::onStep, this);
}

std::vector<Page> Catalog::matching(const Rml::String& text) const {
    const Rml::String wanted = Rml::StringUtilities::ToLower(text);
    std::string_view group;
    std::vector<Page> found;
    for (const Entry& entry : entries) {
        const Rml::String name = Rml::StringUtilities::ToLower(Rml::String(entry.title) + " " + Rml::String(entry.group));
        if (!name.contains(wanted))
            continue;
        const bool first = entry.group != group;
        group = entry.group;
        found.push_back({Rml::String(entry.id), Rml::String(entry.title), Rml::String(entry.icon), first ? Rml::String(group) : Rml::String()});
    }
    return found;
}

void Catalog::toggleSidebar() {
    sidebar = !sidebar;
    model.dirty("sidebar");
}

void Catalog::onSearch(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    RmlKit::UI::Model::requireNoArguments(arguments, "searchPages");
    //! data-value stores the text after this event runs, so the event carries the newer text.
    search = event.GetParameter<Rml::String>("value", search);
    pages = matching(search);
    model.dirty("pages");
}

void Catalog::onToggleSidebar(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    RmlKit::UI::Model::requireNoArguments(arguments, "toggleSidebar");
    toggleSidebar();
}

void Catalog::onToggleDrawer(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    RmlKit::UI::Model::requireNoArguments(arguments, "toggleDrawer");
    drawer = !drawer;
    model.dirty("drawer");
}

void Catalog::onPickPage(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        RmlKit::UI::fatal("pickPage takes one argument: the page");
    drawer = false;
    model.dirty("drawer");
    show(arguments[0].Get<Rml::String>());
}

void Catalog::onOpenLink(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        RmlKit::UI::fatal("openLink takes one argument: the address");
    //! A browser can block the new tab, and the page stays usable then.
    if (!SDL_OpenURL(arguments[0].Get<Rml::String>().c_str()))
        model.report(RmlKit::UI::ReportLevel::Warning, "playground", std::format("The address did not open: {}", SDL_GetError()));
}

void Catalog::onStep(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        RmlKit::UI::fatal("pageStep takes one argument: the step");
    const std::ptrdiff_t count = std::ssize(entries);
    const std::ptrdiff_t at = std::ranges::find(entries, model.navigation.view, &Entry::id) - std::begin(entries);
    show(Rml::String(entries[(at + arguments[0].Get<int>() + count) % count].id));
}

}
