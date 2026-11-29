#include "Pages.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <ranges>
#include <string_view>
#include <vector>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/FileInterface.h>
#include <SDL3/SDL_clipboard.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

using RmlKit::UI::fatal;
using RmlKit::UI::Model;

namespace {

Rml::Element* blockOf(const Rml::Event& event) {
    for (Rml::Element* element = event.GetCurrentElement(); element; element = element->GetParentNode())
        if (element->IsClassSet("pg-block"))
            return element;
    fatal("The event needs an element in a demo-block");
}

Rml::Element& childOf(Rml::Element& block, const char* selector) {
    return *block.QuerySelector(selector);
}

Rml::String dedent(const std::string_view source) {
    std::vector<std::string_view> lines;
    for (const auto line : std::views::split(source, '\n'))
        lines.emplace_back(line.begin(), line.end());
    std::size_t indent = Rml::String::npos;
    for (const std::string_view line : lines)
        if (const std::size_t first = line.find_first_not_of(' '); first != Rml::String::npos)
            indent = std::min(indent, first);
    Rml::String text;
    for (const std::string_view line : lines) {
        if (line.find_first_not_of(' ') == Rml::String::npos)
            continue;
        text += line.substr(indent);
        text += '\n';
    }
    return text;
}

Rml::String sourceOf(Rml::Element& block) {
    Rml::Element* view = &block;
    while (!view->IsClassSet("view"))
        view = view->GetParentNode();
    const Rml::String path = std::format("UI/Views/{}.rml", view->GetId());
    Rml::String rml;
    if (!Rml::GetFileInterface()->LoadFile(path, rml))
        fatal(std::format("RmlUi cannot read {}", path));
    const std::size_t at = rml.find(std::format("<demo-block title=\"{}\"", block.GetAttribute<Rml::String>("example", "")));
    const std::size_t start = rml.find('\n', at);
    const std::size_t end = rml.find("</demo-block>", start);
    if (at == Rml::String::npos || end == Rml::String::npos)
        fatal(std::format("{} has no example {}", path, block.GetAttribute<Rml::String>("example", "")));
    return dedent(std::string_view(rml).substr(start + 1, end - start - 1));
}


}

Pages::Pages(Model& model, Toaster& toaster) : toaster(toaster) {
    model.bindEvent("showExample", &Pages::onShow, this);
    model.bindEvent("copyExample", &Pages::onCopy, this);
}

void Pages::onShow(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        fatal("showExample takes one argument: true for the code");
    const bool code = arguments[0].Get<bool>();
    Rml::Element& block = *blockOf(event);
    Rml::Element& editor = childOf(block, ".pg-code-box > code-editor");
    if (code && !editor.HasAttribute("value")) {
        Rml::String source = sourceOf(block);
        source.pop_back();
        editor.SetAttribute("value", source);
    }
    block.SetClass("code", code);
    childOf(block, ".pg-show-code").SetClass("on", code);
    childOf(block, ".pg-show-preview").SetClass("on", !code);
}

void Pages::onCopy(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    Model::requireNoArguments(arguments, "copyExample");
    SDL_SetClipboardText(sourceOf(*blockOf(event)).c_str());
    toaster.show("success", "Copied", "The code is on the clipboard.");
}

}
