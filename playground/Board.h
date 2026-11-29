#pragma once

#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct BoardCard {
    int id = 0;
    Rml::String title;
    Rml::String label;
    Rml::String person;
};

struct BoardColumn {
    Rml::String title;
    std::vector<BoardCard> cards;
};

//! The kanban board. A card that lands on another card goes in front of it.
class Board {
public:
    explicit Board(RmlKit::UI::Model& model);
    Board(const Board&) = delete;
    Board& operator=(const Board&) = delete;

private:
    void onDrop(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments);

    RmlKit::UI::Model& model;
    std::vector<BoardColumn> columns;
};

}
