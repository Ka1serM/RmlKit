#include "Catalog.h"

#include <algorithm>
#include <iterator>
#include <string_view>
#include <utility>

#include <RmlUi/Core/StringUtilities.h>

#include "RmlKit/UI/Backend/OpenLink.h"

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
    {"Data", "todos", "Server", "list"},
    {"Behaviors", "drop", "Drag and drop", "hand-grab"},
    {"Behaviors", "hotkeys", "Hotkeys", "keyboard"},
    {"Behaviors", "splitter", "Splitter", "columns-2"},
    {"Windows", "windows", "Multiple windows", "app-window"},
    {"Windows", "titlebar", "Title bar buttons", "restore"},
    {"Windows", "tray", "System tray", "inbox"},
    {"Windows", "update", "Self update", "download"},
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
    model.on("searchPages", [this](Rml::Event& event) { onSearch(event); });
    model.on("toggleSidebar", [this] { toggleSidebar(); });
    model.on("toggleDrawer", [this] { toggleDrawer(); });
    model.on("pickPage", [this](const Rml::String& page) { pick(page); });
    model.on("openLink", [this](const Rml::String& address) { openLink(address); });
    model.on("pageStep", [this](const int offset) { step(offset); });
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

void Catalog::onSearch(Rml::Event& event) {
    //! data-value stores the text after this event runs, so the event carries the newer text.
    search = event.GetParameter<Rml::String>("value", search);
    pages = matching(search);
    model.dirty("pages");
}

void Catalog::toggleDrawer() {
    drawer = !drawer;
    model.dirty("drawer");
}

void Catalog::pick(const Rml::String& page) {
    drawer = false;
    model.dirty("drawer");
    show(page);
}

void Catalog::openLink(const Rml::String& address) {
    if (const auto opened = RmlKit::UI::openLink(address); !opened)
        model.report(RmlKit::UI::ReportLevel::Warning, "playground", opened.error().message);
}

void Catalog::step(const int offset) {
    const std::ptrdiff_t count = std::ssize(entries);
    const std::ptrdiff_t at = std::ranges::find(entries, model.navigation.view, &Entry::id) - std::begin(entries);
    show(Rml::String(entries[(at + offset + count) % count].id));
}

}
