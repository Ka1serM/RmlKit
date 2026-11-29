#pragma once

#include <optional>
#include <unordered_map>
#include <vector>

#include <RmlUi/Core/Decorator.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/ObserverPtr.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/Types.h>

namespace Rml {
class Context;
class ElementText;
}

namespace RmlKit::UI {

//! Selects text outside text fields like a web page. As in CSS, the closest user-select of none or text decides; auto leaves controls not selectable.
class TextSelection final : public Rml::EventListener {
public:
    //! RmlUi must know the property user-select before it reads a style sheet.
    static void registerUserSelect();

    explicit TextSelection(Rml::Context& context);
    TextSelection(const TextSelection&) = delete;
    TextSelection& operator=(const TextSelection&) = delete;
    ~TextSelection() override;

    //! True when the point is on a line of selectable text of the element.
    static bool isTextAt(Rml::Element& element, Rml::Vector2f point);
    //! True when the point is on selected text.
    bool covers(Rml::Vector2f point) const;
    void copy() const;
    //! Selects all text of the document that holds the selection.
    void selectAll();

    void ProcessEvent(Rml::Event& event) override;

private:
    //! RmlUi draws a decorator after the background and before the children, so the highlight lies behind the glyphs and clips like them.
    class Painter final : public Rml::Decorator {
    public:
        explicit Painter(TextSelection& selection) : selection(selection) {}
        Rml::DecoratorDataHandle GenerateElementData(Rml::Element* element, Rml::BoxArea paintArea) const override;
        void ReleaseElementData(Rml::DecoratorDataHandle) const override {}
        void RenderElement(Rml::Element* element, Rml::DecoratorDataHandle) const override;

    private:
        TextSelection& selection;
    };

    class PainterInstancer final : public Rml::DecoratorInstancer {
    public:
        explicit PainterInstancer(TextSelection& selection) : painter(Rml::MakeShared<Painter>(selection)) {}
        Rml::SharedPtr<Rml::Decorator> InstanceDecorator(const Rml::String&, const Rml::PropertyDictionary&, const Rml::DecoratorInstancerInterface&) override {
            return painter;
        }

    private:
        Rml::SharedPtr<Painter> painter;
    };

    struct Caret {
        Rml::ObserverPtr<Rml::Element> text;
        int line = 0;
        int offset = 0;
    };

    struct Range {
        Rml::ObserverPtr<Rml::Element> text;
        int fromLine = 0;
        int fromOffset = 0;
        int toLine = 0;
        int toOffset = 0;
    };

    struct Painted {
        Rml::ObserverPtr<Rml::Element> element;
        std::optional<Rml::Property> ownDecorator;
        std::vector<int> ranges;
        Rml::Geometry geometry;
    };

    void press(Rml::Element* target, Rml::Vector2f point, bool extend);
    void drag(Rml::Element* target, Rml::Vector2f point);
    void showCursor(Rml::Element* target, Rml::Vector2f point);
    void selectWord(const Caret& caret);
    void selectBlock(Rml::Element& block);
    void clear();
    void apply();
    void paint(Rml::Element& element);
    Painted& install(Rml::Element& element);
    void restore(const Painted& painted) const;
    bool hasSelection() const;
    int countClick(Rml::Vector2f point);

    Rml::Context& context;
    PainterInstancer instancer;
    Caret anchor;
    Caret focus;
    bool dragging = false;
    bool textCursor = false;
    int clicks = 0;
    double lastClickTime = 0;
    Rml::Vector2f lastClickPoint;
    Rml::ObserverPtr<Rml::Element> colour;
    std::vector<Range> ranges;
    std::unordered_map<const Rml::Element*, Painted> painted;
};

}
