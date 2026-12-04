#include "RmlKit/UI/Backend/WindowButtonLayout.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace RmlKit::UI {

namespace {

std::vector<Rml::String> parseSide(std::string_view side) {
    std::vector<Rml::String> buttons;
    while (!side.empty()) {
        const std::size_t comma = side.find(',');
        std::string_view name = side.substr(0, comma);
        while (!name.empty() && name.front() == ' ')
            name.remove_prefix(1);
        while (!name.empty() && name.back() == ' ')
            name.remove_suffix(1);
        if (name == "minimize" || name == "maximize" || name == "close")
            buttons.emplace_back(name);
        if (comma == std::string_view::npos)
            break;
        side.remove_prefix(comma + 1);
    }
    return buttons;
}

}

WindowButtonLayout parseGnomeLayout(const std::string_view layout) {
    const std::size_t colon = layout.find(':');
    if (colon == std::string_view::npos)
        return {"gnome", parseSide(layout), {}};
    return {"gnome", parseSide(layout.substr(0, colon)), parseSide(layout.substr(colon + 1))};
}

void completeWindowButtons(WindowButtonLayout& layout) {
    const auto has = [](const std::vector<Rml::String>& side, const std::string_view name) { return std::ranges::find(side, name) != side.end(); };
    const bool closeAtStart = has(layout.start, "close");
    std::vector<Rml::String>& side = closeAtStart ? layout.start : layout.end;
    if (!has(side, "close"))
        side.emplace_back("close");
    std::vector<Rml::String> missing;
    for (const std::string_view name : std::array<std::string_view, 2>{"minimize", "maximize"})
        if (!has(layout.start, name) && !has(layout.end, name))
            missing.emplace_back(name);
    //! The added buttons go on the inner side, so close stays at the window edge.
    side.insert(closeAtStart ? side.end() : side.begin(), missing.begin(), missing.end());
}

std::optional<std::string_view> readPlatformFile(std::string_view path) {
    constexpr std::string_view folder = "UI/Platform/WindowButtons/";
    if (path.starts_with('/'))
        path.remove_prefix(1);
    if (!path.starts_with(folder))
        return std::nullopt;
    path.remove_prefix(folder.size());
    const WindowButtonLayout& layout = getWindowButtonLayout();
    if (const auto file = layout.files.find(path); file != layout.files.end())
        return std::string_view(file->second);
    //! RmlUi rejects a style sheet without a rule.
    if (path == "style.rcss")
        return std::string_view(".window-buttons {}");
    return std::nullopt;
}

}
