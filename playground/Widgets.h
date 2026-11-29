#pragma once

#include <vector>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct ChatMessage {
    bool mine = false;
    Rml::String text;
};

struct ChartMonth {
    Rml::String name;
    int desktop = 0;
    int mobile = 0;
};

struct WidgetModel {
    Rml::String code;
    std::vector<Rml::String> codeSlots;
    std::vector<Rml::String> tags{"RmlUi", "shadcn"};
    Rml::String tag;
    std::vector<int> stars{1, 2, 3, 4, 5};
    int rating = 4;
    int hovered = 0;
    int slide = 0;
    int step = 1;
    int page = 2;
    int goal = 350;
    int codeSize = 0;
    float contextX = 0;
    float contextY = 0;
    bool collapsed = true;
    bool group = true;
    bool wrap = true;
    Rml::String alignment = "left";
    Rml::String draft;
    std::vector<ChatMessage> messages{{false, "Hi, how can I help you today?"},
                                      {true, "Hey, I have a problem with my account."},
                                      {false, "What seems to be the problem?"},
                                      {true, "I cannot sign in."}};
    std::vector<ChartMonth> months{{"Jan", 186, 80}, {"Feb", 305, 200}, {"Mar", 237, 120}, {"Apr", 73, 190}, {"May", 209, 130}, {"Jun", 214, 140}};
};

class Widgets final : private Rml::EventListener {
public:
    Widgets(RmlKit::UI::Model& model, Rml::Context& context);
    Widgets(const Widgets&) = delete;
    Widgets& operator=(const Widgets&) = delete;
    ~Widgets() override;

private:
    static constexpr std::size_t codeLength = 6;

    void bind(Rml::DataModelConstructor& constructor);
    void fillCode();
    void onCode(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    //! A text field keeps Enter and Backspace from its parents, so the tags field takes them in the capture phase of the whole context.
    void ProcessEvent(Rml::Event& event) override;
    void onTagRemove(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onSend(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);

    RmlKit::UI::Model& model;
    Rml::Context& context;
    WidgetModel widgets;
};

}
