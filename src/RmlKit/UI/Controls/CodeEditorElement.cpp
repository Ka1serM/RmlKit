#include "RmlKit/UI/Controls/CodeEditorElement.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <string_view>

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControlTextArea.h>
#include <RmlUi/Core/Event.h>

namespace RmlKit::UI {

namespace {

//! RmlUi drops white space at the start of a line, and reads two braces in a row as a data expression, so every brace stands alone. A JetBrains Mono letter is 0.6em wide.
void append(Rml::String& markup, const char* kind, const std::string_view text) {
    markup += std::format("<span class=\"{}\">", kind);
    for (std::size_t at = 0; at < text.size(); ++at) {
        const char character = text[at];
        if (character == '{' || character == '}')
            markup += std::format("</span><span class=\"code-data\">{}</span><span class=\"{}\">", character, kind);
        else if (character == ' ')
            markup += "&nbsp;";
        else if (character == '\n') {
            const std::size_t indent = std::min(text.find_first_not_of(' ', at + 1), text.size()) - at - 1;
            markup += std::format("</span></div><div class=\"code-line\"><span style=\"width: {}em;\"></span><span class=\"{}\">",
                                  0.6 * static_cast<double>(indent), kind);
            at += indent;
        } else if (character == '<')
            markup += "&lt;";
        else if (character == '>')
            markup += "&gt;";
        else if (character == '&')
            markup += "&amp;";
        else
            markup += character;
    }
    markup += "</span>";
}

const char* kindOf(const std::string_view word, const bool inTag, const bool afterOpen) {
    if (word.front() == '"')
        return "code-string";
    if (!inTag)
        return "code-text";
    return afterOpen ? "code-tag" : "code-attribute";
}

Rml::String highlight(const std::string_view source) {
    Rml::String markup;
    bool inTag = false;
    bool afterOpen = false;
    std::size_t at = 0;
    while (at < source.size()) {
        const char character = source[at];
        std::size_t end = at + 1;
        if (character == '<' || (inTag && (character == '>' || character == '/' || character == '='))) {
            append(markup, "code-mark", source.substr(at, 1));
            afterOpen = character == '<' || (afterOpen && character == '/');
            inTag = character != '>';
            at = end;
            continue;
        }
        if (inTag && character == '"')
            end = std::min(source.find('"', end), source.size() - 1) + 1;
        else if (inTag && std::isspace(static_cast<unsigned char>(character)))
            afterOpen = false;
        else if (inTag)
            end = std::min(source.find_first_of(" \n=/>\"", end), source.size());
        else
            end = std::min(source.find('<', end), source.size());
        append(markup, kindOf(source.substr(at, end - at), inTag, afterOpen), source.substr(at, end - at));
        at = end;
    }
    return std::format("<div class=\"code-line\">{}</div>", markup);
}

Rml::ElementFormControlTextArea& areaOf(Rml::Element& input) {
    return *rmlui_static_cast<Rml::ElementFormControlTextArea*>(&input);
}

}

CodeEditorElement::CodeEditorElement(const Rml::String& tag) : Rml::Element(tag) {}

CodeEditorElement::~CodeEditorElement() {
    if (!input)
        return;
    input->RemoveEventListener(Rml::EventId::Change, this);
    input->RemoveEventListener(Rml::EventId::Scroll, this);
}

void CodeEditorElement::build() {
    Rml::ElementDocument* document = GetOwnerDocument();
    lines = AppendChild(document->CreateElement("div"));
    lines->SetClass("code-lines", true);
    input = AppendChild(document->CreateElement("textarea"));
    input->SetClass("code-input", true);
    input->SetAttribute("spellcheck", "false");
    input->SetAttribute("wrap", "nowrap");
    if (HasAttribute("readonly"))
        input->SetAttribute("readonly", "");
    input->AddEventListener(Rml::EventId::Change, this);
    input->AddEventListener(Rml::EventId::Scroll, this);
    show();
}

void CodeEditorElement::OnUpdate() {
    if (!input && GetOwnerDocument())
        build();
}

void CodeEditorElement::OnAttributeChange(const Rml::ElementAttributes& changed) {
    Rml::Element::OnAttributeChange(changed);
    if (input && changed.find("readonly") != changed.end()) {
        if (HasAttribute("readonly"))
            input->SetAttribute("readonly", "");
        else
            input->RemoveAttribute("readonly");
    }
    if (changed.find("value") == changed.end())
        return;
    const Rml::String value = GetAttribute<Rml::String>("value", "");
    if (value == text)
        return;
    text = value;
    show();
}

void CodeEditorElement::show() {
    if (!input)
        return;
    lines->SetInnerRML(highlight(text));
    if (areaOf(*input).GetValue() != text)
        areaOf(*input).SetValue(text);
}

void CodeEditorElement::ProcessEvent(Rml::Event& event) {
    if (event.GetId() == Rml::EventId::Scroll) {
        lines->SetScrollLeft(input->GetScrollLeft());
        lines->SetScrollTop(input->GetScrollTop());
        return;
    }
    event.StopPropagation();
    const Rml::String value = areaOf(*input).GetValue();
    if (value == text)
        return;
    text = value;
    lines->SetInnerRML(highlight(text));
    SetAttribute("value", text);
    DispatchEvent(Rml::EventId::Change, {{"value", Rml::Variant(text)}});
}

}
