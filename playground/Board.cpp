#include "Board.h"

#include <algorithm>
#include <format>
#include <utility>

#include <RmlUi/Core/Element.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

using RmlKit::UI::fatal;
using RmlKit::UI::Model;

namespace {

int cardOf(const Rml::Element* element) {
    for (; element; element = element->GetParentNode())
        if (element->HasAttribute("card"))
            return element->GetAttribute<int>("card", -1);
    return -1;
}

}

Board::Board(Model& model)
    : model(model),
      columns{
          {"Backlog", {{0, "Add a context menu", "Feature", "AL"}, {1, "Write the release notes", "Docs", "GH"}, {2, "Measure the frame time", "Chore", "DK"}}},
          {"In progress", {{3, "Draw the file tree", "Feature", "AT"}, {4, "Align the pages", "Fix", "BL"}}},
          {"Done", {{5, "Match the shadcn motion", "Feature", "AL"}}}} {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto card = constructor.RegisterStruct<BoardCard>();
        card.RegisterMember("id", &BoardCard::id);
        card.RegisterMember("title", &BoardCard::title);
        card.RegisterMember("label", &BoardCard::label);
        card.RegisterMember("person", &BoardCard::person);
        constructor.RegisterArray<std::vector<BoardCard>>();
        auto column = constructor.RegisterStruct<BoardColumn>();
        column.RegisterMember("title", &BoardColumn::title);
        column.RegisterMember("cards", &BoardColumn::cards);
        constructor.RegisterArray<std::vector<BoardColumn>>();
        constructor.Bind("board", &columns);
    });
    model.on("boardDrop", [this](Rml::Event& event, const int column) { onDrop(event, column); });
}

void Board::onDrop(Rml::Event& event, const int column) {
    if (column < 0 || column >= static_cast<int>(columns.size()))
        fatal(std::format("boardDrop: the board has {} columns, not a column {}", columns.size(), column));
    BoardColumn& target = columns[static_cast<std::size_t>(column)];
    const int id = cardOf(static_cast<Rml::Element*>(event.GetParameter<void*>("drag_element", nullptr)));
    const int before = cardOf(event.GetTargetElement());
    if (id < 0 || id == before)
        return;
    for (BoardColumn& source : columns) {
        const auto found = std::ranges::find(source.cards, id, &BoardCard::id);
        if (found == source.cards.end())
            continue;
        BoardCard card = std::move(*found);
        source.cards.erase(found);
        target.cards.insert(std::ranges::find(target.cards, before, &BoardCard::id), std::move(card));
        break;
    }
    model.dirty("board");
}

}
