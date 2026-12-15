#pragma once

#include <unordered_map>
#include <utility>
#include <vector>

#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/XMLNodeHandler.h>

namespace RmlKit::UI {

//! A tag from an RML file: ${name} is an attribute, ${?a|b text} keeps text if a or b is set, and a child with slot="x" goes into that slot.
class ComponentHandler final : public Rml::XMLNodeHandler {
public:
    explicit ComponentHandler(Rml::String path) : path(std::move(path)) {}

    struct Slots {
        Rml::String component;
        Rml::Element* root = nullptr;
        Rml::Element* content = nullptr;
        std::unordered_map<Rml::String, Rml::Element*> named;
    };

    //! Registers each RML file of folder as the tag of its name.
    static void registerFolder(const Rml::String& folder);

private:
    Rml::Element* ElementStart(Rml::XMLParser* parser, const Rml::String& name, const Rml::XMLAttributes& attributes) override;
    bool ElementEnd(Rml::XMLParser* parser, const Rml::String& name) override;
    bool ElementData(Rml::XMLParser* parser, const Rml::String& data, Rml::XMLDataType type) override;

    Rml::String path;
    //! The parser pops the frame of a tag before its ElementEnd, so the slots of the open tags of this component wait here.
    std::vector<Slots> openSlots;
};

}
