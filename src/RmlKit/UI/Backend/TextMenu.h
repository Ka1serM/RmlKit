#pragma once

#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/ObserverPtr.h>
#include <RmlUi/Core/Types.h>

namespace Rml {
class Context;
class Element;
}

namespace RmlKit::UI {

class TextSelection;

//! Sends an editing shortcut (Ctrl+A/C/V/X/Z/Y) to a text field, which RmlUi handles with Ctrl on every platform.
void sendEditKey(Rml::Element& field, Rml::Input::KeyIdentifier key);

//! The right-click menu of a window: Cut, Copy, Paste and Select all on a text field, where readonly keeps the text; Copy and Select all on selected text.
class TextMenu final : public Rml::EventListener {
public:
    //! Without a selection the menu is only for text fields.
    TextMenu(Rml::Context& context, TextSelection* selection);
    TextMenu(const TextMenu&) = delete;
    TextMenu& operator=(const TextMenu&) = delete;
    ~TextMenu() override;

    void ProcessEvent(Rml::Event& event) override;

private:
    void open(Rml::Element& field, Rml::Vector2f mouse);
    void openForSelection(Rml::Element& target, Rml::Vector2f mouse);
    void close();
    void run(const Rml::String& action);

    Rml::Context& context;
    TextSelection* selection;
    Rml::ObserverPtr<Rml::Element> field;
    Rml::ObserverPtr<Rml::Element> menu;
};

}
