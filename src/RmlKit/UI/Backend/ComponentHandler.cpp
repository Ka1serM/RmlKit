#include "RmlKit/UI/Backend/ComponentHandler.h"

#include <algorithm>
#include <format>
#include <ranges>
#include <string_view>
#include <unordered_set>
#include <utility>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/XMLParser.h>

#include "RmlKit/UI/Backend/EmbeddedResources.h"
#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {

namespace {

constexpr std::string_view extension = ".rml";

Rml::String valueOf(const Rml::XMLAttributes& attributes, const Rml::String& name) {
    const auto found = attributes.find(name);
    return found == attributes.end() ? Rml::String() : Rml::StringUtilities::EncodeRml(found->second.Get<Rml::String>());
}

std::size_t closingBrace(const std::string_view markup, const std::size_t open) {
    int depth = 0;
    for (std::size_t at = open; at < markup.size(); ++at) {
        depth += markup[at] == '{' ? 1 : markup[at] == '}' ? -1 : 0;
        if (depth == 0)
            return at;
    }
    fatal(std::format("A component has an open placeholder: {}", markup.substr(open)));
}

bool anyGiven(const std::string_view names, const Rml::XMLAttributes& attributes, std::unordered_set<Rml::String>& used) {
    bool given = false;
    for (const auto name : std::views::split(names, '|')) {
        const Rml::String key(name.begin(), name.end());
        used.insert(key);
        given = given || attributes.find(key) != attributes.end();
    }
    return given;
}

void expand(std::string_view markup, const Rml::XMLAttributes& attributes, std::unordered_set<Rml::String>& used, Rml::String& result) {
    while (true) {
        const std::size_t at = markup.find("${");
        if (at == std::string_view::npos)
            break;
        const std::size_t end = closingBrace(markup, at + 1);
        result += markup.substr(0, at);
        const std::string_view key = markup.substr(at + 2, end - at - 2);
        if (key.starts_with('?')) {
            const std::size_t space = std::min(key.find(' '), key.size());
            if (anyGiven(key.substr(1, space - 1), attributes, used))
                expand(key.substr(std::min(space + 1, key.size())), attributes, used, result);
        } else {
            const Rml::String name(key);
            used.insert(name);
            result += valueOf(attributes, name);
        }
        markup.remove_prefix(end + 1);
    }
    result += markup;
}

Rml::String forwarded(const Rml::XMLAttributes& attributes, const std::unordered_set<Rml::String>& used) {
    Rml::String result;
    for (const auto& [name, value] : attributes)
        if (!used.contains(name))
            result += std::format(" {}=\"{}\"", name, Rml::StringUtilities::EncodeRml(value.Get<Rml::String>()));
    return result;
}

void insertIntoRoot(Rml::String& markup, const Rml::String& attributes) {
    std::size_t end = markup.find('>', markup.find('<'));
    if (end == Rml::String::npos)
        fatal("A component has no root element");
    if (markup[end - 1] == '/')
        --end;
    markup.insert(end, attributes);
}

bool isContentSlot(const Rml::String& name) {
    return name.empty() || name == "optional";
}

//! The root carries the slot that the parent component gave it, so only the elements below it are slots of this component.
void collectSlots(Rml::Element& element, ComponentHandler::Slots& slots) {
    for (int index = 0; index < element.GetNumChildren(); ++index) {
        Rml::Element& child = *element.GetChild(index);
        if (child.HasAttribute("slot")) {
            const Rml::String name = child.GetAttribute<Rml::String>("slot", "");
            if (isContentSlot(name))
                slots.content = &child;
            else
                slots.named[name] = &child;
        }
        collectSlots(child, slots);
    }
}

void clearSlots(Rml::Element& element, const Rml::Element& kept) {
    for (int index = 0; index < element.GetNumChildren(); ++index) {
        Rml::Element& child = *element.GetChild(index);
        if (&child != &kept)
            child.RemoveAttribute("slot");
        clearSlots(child, kept);
    }
}

}

void ComponentHandler::registerFolder(const Rml::String& folder) {
    for (const std::string& file : EmbeddedResources::list(folder)) {
        if (!file.ends_with(extension))
            continue;
        const Rml::String tag = file.substr(0, file.size() - extension.size());
        Rml::XMLParser::RegisterNodeHandler(tag, Rml::MakeShared<ComponentHandler>(std::format("{}/{}", folder, file)));
    }
}

Rml::Element* ComponentHandler::ElementStart(Rml::XMLParser* parser, const Rml::String& name, const Rml::XMLAttributes& attributes) {
    if (attributes.find("data-for") != attributes.end())
        fatal(std::format("The component {} cannot repeat; put data-for on an element around it", name));
    Rml::String source;
    if (!Rml::GetFileInterface()->LoadFile(path, source))
        fatal(std::format("RmlUi cannot read {}", path));
    std::unordered_set<Rml::String> used;
    Rml::String markup;
    markup.reserve(source.size());
    expand(Rml::StringUtilities::StripWhitespace(source), attributes, used, markup);
    insertIntoRoot(markup, forwarded(attributes, used));
    Rml::Element* parent = parser->GetParseFrame()->element;
    const int children = parent->GetNumChildren();
    if (!Rml::Factory::InstanceElementText(parent, markup) || parent->GetNumChildren() != children + 1)
        fatal(std::format("{} must hold one root element", path));
    Rml::Element& root = *parent->GetLastChild();
    Slots slots{.component = name, .root = &root, .content = &root};
    collectSlots(root, slots);
    clearSlots(root, *slots.content);
    parser->PushDefaultHandler();
    openSlots.push_back(std::move(slots));
    return openSlots.back().content;
}

bool ComponentHandler::ElementEnd(Rml::XMLParser*, const Rml::String&) {
    const Slots slots = std::move(openSlots.back());
    openSlots.pop_back();
    Rml::Element* slot = slots.content;
    for (int index = 0; index < slot->GetNumChildren();) {
        Rml::Element* child = slot->GetChild(index);
        const Rml::String name = child->GetAttribute<Rml::String>("slot", "");
        if (isContentSlot(name)) {
            ++index;
            continue;
        }
        const auto target = slots.named.find(name);
        if (target == slots.named.end())
            fatal(std::format("The component {} has no slot {}", slots.component, name));
        child->RemoveAttribute("slot");
        target->second->AppendChild(slot->RemoveChild(child));
    }
    if (slot == slots.root)
        return true;
    const bool optional = slot->GetAttribute<Rml::String>("slot", "") == "optional";
    slot->RemoveAttribute("slot");
    if (optional && slot->GetNumChildren() == 0)
        slot->GetParentNode()->RemoveChild(slot);
    return true;
}

bool ComponentHandler::ElementData(Rml::XMLParser* parser, const Rml::String& data, Rml::XMLDataType) {
    return Rml::Factory::InstanceElementText(parser->GetParseFrame()->element, data);
}

}
