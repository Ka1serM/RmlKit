#pragma once

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/EventListener.h>

namespace RmlKit::UI {

//! <code-editor value readonly>: RML in colour under a text area, so the text can be selected; without readonly it sends change with each edit, so data-value binds it.
class CodeEditorElement final : public Rml::Element, private Rml::EventListener {
public:
    explicit CodeEditorElement(const Rml::String& tag);
    ~CodeEditorElement() override;

protected:
    void OnUpdate() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    void ProcessEvent(Rml::Event& event) override;
    void build();
    void show();

    Rml::String text;
    Rml::Element* lines = nullptr;
    Rml::Element* input = nullptr;
};

}
