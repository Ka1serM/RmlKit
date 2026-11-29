#include "Board.h"

#include <algorithm>
#include <utility>

#include <RmlUi/Core/Element.h>

namespace Playground {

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
    model.bindEvent("boardDrop", &Board::onDrop, this);
}

void Board::onDrop(Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& arguments) {
    BoardColumn& target = columns[Model::indexArgument(arguments, "boardDrop", columns.size())];
    const int id = cardOf(static_cast<Rml::Element*>(event.GetParameter<void*>("drag_element", nullptr)));
    const int before = cardOf(event.GetTargetElement());
    if (id < 0 || id == before)
        return;
    for (BoardColumn& column : columns) {
        const auto found = std::ranges::find(column.cards, id, &BoardCard::id);
        if (found == column.cards.end())
            continue;
        BoardCard card = std::move(*found);
        column.cards.erase(found);
        target.cards.insert(std::ranges::find(target.cards, before, &BoardCard::id), std::move(card));
        break;
    }
    model.dirty("board");
}

}
