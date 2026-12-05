#pragma once

#include <atomic>
#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Types.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/UI/Controls/VirtualGrid.h"
#include "RmlKit/UI/Models/ListSelection.h"
#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct Demo {
    Rml::String platform;
    int count = 0;
    Rml::String name;
    Rml::String notes = "A text area keeps its line breaks.\nRight-click it for its menu.";
    Rml::String secret;
    bool working = false;
    int percent = 0;
    bool wifi = true;
    bool bluetooth = false;
    bool terms = false;
    Rml::String plan = "pro";
    Rml::String density = "cozy";
    Rml::String fruit = "apple";
    float volume = 40;
    Rml::String color = "#3b82f6";
    Rml::String tab = "account";
    Rml::String open;
    Rml::String framework;
    Rml::String accordion = "style";
    Rml::String dashboard = "overview";
    Rml::String code = "<card title=\"Hello\" description=\"Edit the RML on the left.\">\n    <btn variant=\"primary\" icon=\"check\">Save</btn>\n</card>";
    bool bold = false;
    bool italic = true;
    bool underline = false;
    bool showStatus = true;
    bool showPanel = false;
    int quantity = 1;
    Rml::String action = "None yet";
    int saves = 0;
    Rml::String file;
    Rml::String dropped;
    int selected = 0;
    int pickedCard = -1;
};

struct ListItem {
    Rml::String title;
    Rml::String detail;
    bool selected = false;
};

struct Card {
    int index = 0;
    Rml::String title;
};

struct Chip {
    Rml::String title;
    bool right = false;
};

//! What the pages show. The data model reads these fields; a change shows after Model::dirty("demo").
class Samples {
public:
    static constexpr const char* platform = PLATFORM_WEB ? "Web" : PLATFORM_WINDOWS ? "Windows" : "Linux";

    Samples(RmlKit::UI::Model& model, SDL_Window* window);
    Samples(const Samples&) = delete;
    Samples& operator=(const Samples&) = delete;

private:
    static constexpr int cardCount = 10000;

    void bind(Rml::DataModelConstructor& constructor);
    void showSelection();
    void onAdd(int step);
    void onGreet();
    void onMessage(const Rml::String& level);
    void onStartJob();
    void onStopJob();
    void onAction(const Rml::String& action);
    void onSave();
    void onOpenFile();
    void onDropFile(Rml::Event& event);
    void onMoveChip(Rml::Event& event, bool right);
    void onPickItem(Rml::Event& event, int index);
    void onSelectAll();
    void onRemoveItems();
    void onResetItems();
    void onPickCard(int index);

    void fillItems();

    RmlKit::UI::Model& model;
    SDL_Window* window;
    Demo demo;
    std::vector<Rml::String> frameworks{"RmlUi", "SDL", "NoorRHI", "FreeType", "HarfBuzz"};
    std::vector<ListItem> items;
    RmlKit::UI::ListSelection<Rml::String> selection;
    std::vector<Chip> chips;
    RmlKit::UI::GridModel<Card> cards;
    RmlKit::UI::VirtualGrid<Card> grid;
    //! Each start or stop takes a new number; a job that sees another number has been stopped or replaced.
    std::atomic<int> job = 0;
};

}
