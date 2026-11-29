#include "RmlKit/UI/Backend/TextSelection.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <ranges>
#include <string_view>
#include <utility>

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StyleSheetSpecification.h>
#include <RmlUi/Core/StyleSheetTypes.h>
#include <RmlUi/Core/SystemInterface.h>
#include <RmlUi/Core/TextShapingContext.h>

#include "RmlKit/UI/Backend/Hotkeys.h"

namespace RmlKit::UI {

namespace {

constexpr const char* colourClass = "text-selection";
constexpr double multiClickSeconds = 0.5;
constexpr float multiClickDistanceDp = 4.0f;

struct LineBox {
    float left = 0;
    float top = 0;
    float right = 0;
    float bottom = 0;

    bool contains(const Rml::Vector2f point) const { return point.x >= left && point.x < right && point.y >= top && point.y < bottom; }
};

bool handlesPointer(const Rml::Element& element) {
    constexpr std::array<std::string_view, 6> events{"data-event-click",   "data-event-dblclick",  "data-event-mousedown",
                                                     "data-event-mouseup", "data-event-dragstart", "data-event-drag"};
    for (const auto& [name, value] : element.GetAttributes())
        if (std::ranges::contains(events, name))
            return true;
    return false;
}

bool blocksSelection(const Rml::Element& element) {
    const Rml::String& tag = element.GetTagName();
    if (tag == "button" || tag == "input" || tag == "textarea" || tag == "select")
        return true;
    if (element.IsClassSet("window-drag-region") || handlesPointer(element))
        return true;
    const Rml::ComputedValues& style = element.GetComputedValues();
    if (style.drag() != Rml::Style::Drag::None || style.tab_index() == Rml::Style::TabIndex::Auto)
        return true;
    const Rml::String cursor = style.cursor();
    return !cursor.empty() && cursor != "text";
}

enum class UserSelect { Auto, None, Text };

Rml::PropertyId userSelect{};

bool isSelectable(Rml::ElementText& text) {
    const Rml::Element* document = text.GetOwnerDocument();
    for (Rml::Element* element = text.GetParentNode(); element && element != document; element = element->GetParentNode()) {
        const auto value = static_cast<UserSelect>(element->GetProperty(userSelect)->Get<int>());
        if (value != UserSelect::Auto)
            return value == UserSelect::Text;
        if (blocksSelection(*element))
            return false;
    }
    return true;
}

bool isWordByte(const unsigned char byte) {
    return byte >= 0x80 || std::isalnum(byte) || byte == '_';
}

bool isContinuationByte(const unsigned char byte) {
    return (byte & 0xC0) == 0x80;
}

int nextBoundary(const Rml::String& text, int offset) {
    ++offset;
    while (offset < static_cast<int>(text.size()) && isContinuationByte(static_cast<unsigned char>(text[offset])))
        ++offset;
    return offset;
}

Rml::ElementText* textOf(const Rml::ObserverPtr<Rml::Element>& element) {
    return rmlui_dynamic_cast<Rml::ElementText*>(element.get());
}

int lineCount(Rml::ElementText& text) {
    return static_cast<int>(text.GetLines().size());
}

int lineEnd(Rml::ElementText& text, const int line) {
    return static_cast<int>(text.GetLines()[line].text.size());
}

LineBox lineBox(Rml::ElementText& text, const int line) {
    const Rml::ElementText::Line& entry = text.GetLines()[line];
    const Rml::FontMetrics& metrics = Rml::GetFontEngineInterface()->GetFontMetrics(text.GetFontFaceHandle());
    const float height = std::max(text.GetComputedValues().line_height().value, metrics.ascent + metrics.descent);
    const Rml::Vector2f baseline = text.GetAbsoluteOffset(Rml::BoxArea::Border) + entry.position;
    const float top = baseline.y - metrics.ascent - (height - metrics.ascent - metrics.descent) / 2;
    return {baseline.x, top, baseline.x + static_cast<float>(entry.width), top + height};
}

float widthTo(Rml::ElementText& text, const int line, const int offset) {
    const Rml::String& entry = text.GetLines()[line].text;
    const size_t end = std::min(static_cast<size_t>(offset), entry.size());
    const Rml::ComputedValues& computed = text.GetComputedValues();
    const Rml::TextShapingContext shaping{computed.language(), computed.direction(), computed.font_kerning(), computed.letter_spacing()};
    return static_cast<float>(
        Rml::GetFontEngineInterface()->GetStringWidth(text.GetFontFaceHandle(), Rml::StringView(entry.data(), entry.data() + end), shaping));
}

//! A binary search over the character boundaries, since the width of a prefix grows with its length.
int offsetAt(Rml::ElementText& text, const int line, const float x) {
    const Rml::String& entry = text.GetLines()[line].text;
    const float local = x - lineBox(text, line).left;
    int low = 0;
    int high = static_cast<int>(entry.size());
    if (local <= 0)
        return 0;
    if (local >= widthTo(text, line, high))
        return high;
    while (true) {
        int middle = (low + high) / 2;
        while (middle > low && isContinuationByte(static_cast<unsigned char>(entry[middle])))
            --middle;
        if (middle == low)
            break;
        if (widthTo(text, line, middle) <= local)
            low = middle;
        else
            high = middle;
    }
    const int next = nextBoundary(entry, low);
    return local - widthTo(text, line, low) <= widthTo(text, line, next) - local ? low : next;
}

Rml::Element* blockOf(const Rml::Element& text) {
    Rml::Element* element = text.GetParentNode();
    while (element->GetParentNode() && element->GetComputedValues().display() == Rml::Style::Display::Inline)
        element = element->GetParentNode();
    return element;
}

bool preservesNewlines(const Rml::Element& text) {
    const Rml::Style::WhiteSpace space = text.GetComputedValues().white_space();
    return space == Rml::Style::WhiteSpace::Pre || space == Rml::Style::WhiteSpace::Preline || space == Rml::Style::WhiteSpace::Prewrap;
}

int indexOf(const Rml::Element& child) {
    const Rml::Element& parent = *child.GetParentNode();
    for (int i = 0, count = parent.GetNumChildren(); i < count; ++i)
        if (parent.GetChild(i) == &child)
            return i;
    return -1;
}

std::vector<int> pathOf(const Rml::Element& element) {
    std::vector<int> path;
    const Rml::Element* document = element.GetOwnerDocument();
    for (const Rml::Element* node = &element; node != document; node = node->GetParentNode())
        path.push_back(indexOf(*node));
    std::ranges::reverse(path);
    return path;
}

template <class Visit>
void forEachTextIn(Rml::Element& element, Visit& visit) {
    if (auto* text = rmlui_dynamic_cast<Rml::ElementText*>(&element)) {
        visit(*text);
        return;
    }
    for (int i = 0, count = element.GetNumChildren(); i < count; ++i)
        forEachTextIn(*element.GetChild(i), visit);
}

//! Walks in document order from one text node to a later one with a stack of child indices, so each step costs O(1).
template <class Visit>
void forEachTextBetween(Rml::Element& from, const Rml::Element& to, Visit visit) {
    struct Frame {
        Rml::Element* parent;
        int index;
    };
    std::vector<Frame> frames;
    const Rml::Element* document = from.GetOwnerDocument();
    for (Rml::Element* node = &from; node != document; node = node->GetParentNode())
        frames.push_back({node->GetParentNode(), indexOf(*node)});
    std::ranges::reverse(frames);
    Rml::Element* element = &from;
    while (true) {
        if (auto* text = rmlui_dynamic_cast<Rml::ElementText*>(element)) {
            visit(*text);
            if (element == &to)
                return;
        } else if (element->GetNumChildren() > 0) {
            frames.push_back({element, 0});
            element = element->GetChild(0);
            continue;
        }
        while (!frames.empty() && ++frames.back().index >= frames.back().parent->GetNumChildren())
            frames.pop_back();
        if (frames.empty())
            return;
        element = frames.back().parent->GetChild(frames.back().index);
    }
}

struct Hit {
    Rml::ElementText* text = nullptr;
    int line = 0;
};

Hit textAt(Rml::Element& element, const Rml::Vector2f point) {
    for (int i = 0, count = element.GetNumChildren(); i < count; ++i) {
        auto* text = rmlui_dynamic_cast<Rml::ElementText*>(element.GetChild(i));
        if (!text)
            continue;
        for (int line = 0, lines = lineCount(*text); line < lines; ++line)
            if (lineBox(*text, line).contains(point))
                return isSelectable(*text) ? Hit{text, line} : Hit{};
    }
    return {};
}

Hit nearestText(Rml::Element& scope, const Rml::Vector2f point) {
    Hit nearest;
    std::pair<float, float> nearestDistance;
    auto visit = [&](Rml::ElementText& text) {
        if (lineCount(text) == 0 || !isSelectable(text))
            return;
        for (int line = 0, lines = lineCount(text); line < lines; ++line) {
            const LineBox box = lineBox(text, line);
            const std::pair distance{std::max({box.top - point.y, point.y - box.bottom, 0.0f}), std::max({box.left - point.x, point.x - box.right, 0.0f})};
            if (nearest.text && distance >= nearestDistance)
                continue;
            nearest = {&text, line};
            nearestDistance = distance;
        }
    };
    forEachTextIn(scope, visit);
    return nearest;
}

bool isBefore(Rml::ElementText& a, const int aLine, const int aOffset, Rml::ElementText& b, const int bLine, const int bOffset) {
    if (&a == &b)
        return std::pair(aLine, aOffset) < std::pair(bLine, bOffset);
    return pathOf(a) < pathOf(b);
}

}

Rml::DecoratorDataHandle TextSelection::Painter::GenerateElementData(Rml::Element*, Rml::BoxArea) const {
    //! RmlUi renders no decorator whose data handle is zero.
    return 1;
}

void TextSelection::Painter::RenderElement(Rml::Element* element, Rml::DecoratorDataHandle) const {
    selection.paint(*element);
}

void TextSelection::registerUserSelect() {
    userSelect = Rml::StyleSheetSpecification::RegisterProperty("user-select", "auto", false).AddParser("keyword", "auto, none, text").GetId();
}

TextSelection::TextSelection(Rml::Context& context) : context(context), instancer(*this) {
    //! In the capture phase, so a handler that stops the event cannot hide a press from the selection.
    context.AddEventListener("mousedown", this, true);
    context.AddEventListener("mousemove", this, true);
    context.AddEventListener("mouseup", this, true);
    context.AddEventListener("keydown", this, true);
}

TextSelection::~TextSelection() {
    clear();
    context.RemoveEventListener("mousedown", this, true);
    context.RemoveEventListener("mousemove", this, true);
    context.RemoveEventListener("mouseup", this, true);
    context.RemoveEventListener("keydown", this, true);
}

bool TextSelection::isTextAt(Rml::Element& element, const Rml::Vector2f point) {
    return textAt(element, point).text != nullptr;
}

namespace {

LineBox highlightBox(Rml::ElementText& text, const int line, const int fromLine, const int fromOffset, const int toLine, const int toOffset) {
    LineBox box = lineBox(text, line);
    const float left = box.left;
    if (line == fromLine)
        box.left = left + widthTo(text, line, fromOffset);
    if (line == toLine)
        box.right = left + widthTo(text, line, toOffset);
    return box;
}

}

bool TextSelection::covers(const Rml::Vector2f point) const {
    for (const Range& range : ranges) {
        Rml::ElementText* text = textOf(range.text);
        if (!text || range.toLine >= lineCount(*text))
            continue;
        for (int line = range.fromLine; line <= range.toLine; ++line)
            if (highlightBox(*text, line, range.fromLine, range.fromOffset, range.toLine, range.toOffset).contains(point))
                return true;
    }
    return false;
}

void TextSelection::ProcessEvent(Rml::Event& event) {
    Rml::Element* target = event.GetTargetElement();
    const Rml::Vector2f point{event.GetParameter<float>("mouse_x", 0), event.GetParameter<float>("mouse_y", 0)};
    switch (event.GetId()) {
    case Rml::EventId::Mousedown:
        if (event.GetParameter<int>("button", 0) == 0)
            press(target, point, event.GetParameter<int>("shift_key", 0) != 0);
        return;
    case Rml::EventId::Mousemove:
        if (dragging)
            drag(target, point);
        showCursor(target, point);
        return;
    case Rml::EventId::Mouseup:
        if (event.GetParameter<int>("button", 0) == 0)
            dragging = false;
        return;
    case Rml::EventId::Keydown: {
        if (isTextField(target) || !hasSelection())
            return;
        int modifiers = 0;
        if (event.GetParameter<int>("ctrl_key", 0))
            modifiers |= Rml::Input::KM_CTRL;
        if (event.GetParameter<int>("shift_key", 0))
            modifiers |= Rml::Input::KM_SHIFT;
        if (event.GetParameter<int>("alt_key", 0))
            modifiers |= Rml::Input::KM_ALT;
        if (event.GetParameter<int>("meta_key", 0))
            modifiers |= Rml::Input::KM_META;
        const Hotkey pressed{static_cast<Rml::Input::KeyIdentifier>(event.GetParameter<int>("key_identifier", Rml::Input::KI_UNKNOWN)), modifiers};
        if (pressed == *parseHotkey("Mod+C"))
            copy();
        else if (pressed == *parseHotkey("Mod+A"))
            selectAll();
        else
            return;
        event.StopPropagation();
        return;
    }
    default:
        return;
    }
}

void TextSelection::press(Rml::Element* target, const Rml::Vector2f point, const bool extend) {
    for (const Rml::Element* element = target; element; element = element->GetParentNode())
        if (element->IsClassSet("text-menu"))
            return;
    const int count = countClick(point);
    const Hit hit = target ? textAt(*target, point) : Hit{};
    if (!hit.text) {
        clear();
        return;
    }
    const Caret caret{hit.text->GetObserverPtr(), hit.line, offsetAt(*hit.text, hit.line, point.x)};
    Rml::ElementText* anchorText = textOf(anchor.text);
    if (extend && anchorText && anchorText->GetOwnerDocument() == hit.text->GetOwnerDocument()) {
        focus = caret;
        dragging = true;
        apply();
        return;
    }
    if (count == 2) {
        selectWord(caret);
        return;
    }
    if (count >= 3) {
        selectBlock(*blockOf(*hit.text));
        return;
    }
    anchor = caret;
    focus = caret;
    dragging = true;
    apply();
}

void TextSelection::drag(Rml::Element* target, const Rml::Vector2f point) {
    Rml::ElementText* anchorText = textOf(anchor.text);
    if (!anchorText) {
        clear();
        return;
    }
    Rml::ElementDocument* document = anchorText->GetOwnerDocument();
    Hit hit;
    if (target && target->GetOwnerDocument() == document)
        hit = nearestText(*target, point);
    if (!hit.text)
        hit = nearestText(*document, point);
    if (!hit.text)
        return;
    focus = {hit.text->GetObserverPtr(), hit.line, offsetAt(*hit.text, hit.line, point.x)};
    apply();
}

void TextSelection::showCursor(Rml::Element* target, const Rml::Vector2f point) {
    if (dragging || (target && textAt(*target, point).text)) {
        Rml::GetSystemInterface()->SetMouseCursor("text");
        textCursor = true;
        return;
    }
    if (!textCursor)
        return;
    textCursor = false;
    Rml::GetSystemInterface()->SetMouseCursor(target ? target->GetComputedValues().cursor() : Rml::String());
}

void TextSelection::selectWord(const Caret& caret) {
    const Rml::String& line = textOf(caret.text)->GetLines()[caret.line].text;
    const int size = static_cast<int>(line.size());
    int start = std::min(caret.offset, size);
    int end = start;
    const auto wordAt = [&line](const int offset) { return isWordByte(static_cast<unsigned char>(line[offset])); };
    if (end < size && wordAt(end)) {
        while (start > 0 && wordAt(start - 1))
            --start;
        while (end < size && wordAt(end))
            ++end;
    } else if (end < size) {
        end = nextBoundary(line, end);
    }
    anchor = {caret.text, caret.line, start};
    focus = {caret.text, caret.line, end};
    dragging = false;
    apply();
}

void TextSelection::selectBlock(Rml::Element& block) {
    Rml::ElementText* first = nullptr;
    Rml::ElementText* last = nullptr;
    auto visit = [&](Rml::ElementText& text) {
        if (lineCount(text) == 0 || !isSelectable(text))
            return;
        if (!first)
            first = &text;
        last = &text;
    };
    forEachTextIn(block, visit);
    if (!first) {
        clear();
        return;
    }
    const int lastLine = lineCount(*last) - 1;
    anchor = {first->GetObserverPtr(), 0, 0};
    focus = {last->GetObserverPtr(), lastLine, lineEnd(*last, lastLine)};
    dragging = false;
    apply();
}

void TextSelection::selectAll() {
    if (Rml::ElementText* text = textOf(anchor.text))
        selectBlock(*text->GetOwnerDocument());
}

void TextSelection::clear() {
    anchor = {};
    focus = {};
    dragging = false;
    apply();
}

bool TextSelection::hasSelection() const {
    Rml::ElementText* from = textOf(anchor.text);
    Rml::ElementText* to = textOf(focus.text);
    return from && to && (from != to || anchor.line != focus.line || anchor.offset != focus.offset);
}

int TextSelection::countClick(const Rml::Vector2f point) {
    const double now = Rml::GetSystemInterface()->GetElapsedTime();
    const float distance = multiClickDistanceDp * context.GetDensityIndependentPixelRatio();
    const Rml::Vector2f moved = point - lastClickPoint;
    const bool repeated = now - lastClickTime <= multiClickSeconds && std::abs(moved.x) <= distance && std::abs(moved.y) <= distance;
    clicks = repeated ? clicks + 1 : 1;
    lastClickTime = now;
    lastClickPoint = point;
    return clicks;
}

void TextSelection::apply() {
    ranges.clear();
    context.RequestNextUpdate(0);
    if (hasSelection()) {
        Rml::ElementText* anchorText = textOf(anchor.text);
        Rml::ElementText* focusText = textOf(focus.text);
        const bool forward = !isBefore(*focusText, focus.line, focus.offset, *anchorText, anchor.line, anchor.offset);
        const Caret& start = forward ? anchor : focus;
        const Caret& end = forward ? focus : anchor;
        Rml::ElementText* startText = textOf(start.text);
        Rml::ElementText* endText = textOf(end.text);
        forEachTextBetween(*startText, *endText, [&](Rml::ElementText& text) {
            if (lineCount(text) == 0 || !isSelectable(text))
                return;
            const int lastLine = lineCount(text) - 1;
            Range range{text.GetObserverPtr(), 0, 0, lastLine, lineEnd(text, lastLine)};
            if (&text == startText) {
                range.fromLine = std::min(start.line, lastLine);
                range.fromOffset = std::min(start.offset, lineEnd(text, range.fromLine));
            }
            if (&text == endText) {
                range.toLine = std::min(end.line, lastLine);
                range.toOffset = std::min(end.offset, lineEnd(text, range.toLine));
            }
            ranges.push_back(std::move(range));
        });
    }

    for (Painted& entry : painted | std::views::values)
        entry.ranges.clear();
    for (int i = 0; i < static_cast<int>(ranges.size()); ++i) {
        Rml::Element& parent = *ranges[i].text->GetParentNode();
        const auto found = painted.find(&parent);
        Painted& entry = found != painted.end() && found->second.element.get() == &parent ? found->second : install(parent);
        entry.ranges.push_back(i);
    }
    std::erase_if(painted, [this](const auto& entry) {
        if (!entry.second.ranges.empty())
            return false;
        restore(entry.second);
        return true;
    });

    if (ranges.empty())
        return;
    Rml::ElementDocument* document = textOf(ranges.front().text)->GetOwnerDocument();
    if (colour && colour->GetOwnerDocument() == document)
        return;
    if (Rml::Element* old = colour.get())
        old->GetParentNode()->RemoveChild(old);
    Rml::Element* element = document->AppendChild(document->CreateElement("div"));
    element->SetClass(colourClass, true);
    colour = element->GetObserverPtr();
}

TextSelection::Painted& TextSelection::install(Rml::Element& element) {
    Painted entry{element.GetObserverPtr(), std::nullopt, {}, {}};
    const Rml::PropertyMap& local = element.GetLocalStyleProperties();
    if (const auto own = local.find(Rml::PropertyId::Decorator); own != local.end())
        entry.ownDecorator = own->second;
    auto decorators = Rml::MakeShared<Rml::DecoratorDeclarationList>();
    decorators->list.push_back({"text-selection", &instancer, {}, Rml::BoxArea::Border});
    if (const Rml::Property* current = element.GetProperty(Rml::PropertyId::Decorator); current && current->unit == Rml::Unit::DECORATOR)
        if (const Rml::DecoratorsPtr list = current->Get<Rml::DecoratorsPtr>())
            decorators->list.insert(decorators->list.end(), list->list.begin(), list->list.end());
    element.SetProperty(Rml::PropertyId::Decorator, Rml::Property(Rml::DecoratorsPtr(std::move(decorators)), Rml::Unit::DECORATOR));
    return painted.insert_or_assign(&element, std::move(entry)).first->second;
}

void TextSelection::restore(const Painted& entry) const {
    Rml::Element* element = entry.element.get();
    if (!element)
        return;
    if (entry.ownDecorator)
        element->SetProperty(Rml::PropertyId::Decorator, *entry.ownDecorator);
    else
        element->RemoveProperty(Rml::PropertyId::Decorator);
}

void TextSelection::paint(Rml::Element& element) {
    const auto found = painted.find(&element);
    if (found == painted.end() || !colour)
        return;
    const Rml::Colourb background = colour->GetComputedValues().background_color();
    if (background.alpha == 0)
        return;
    const Rml::ColourbPremultiplied premultiplied = background.ToPremultiplied(element.GetComputedValues().opacity());
    Rml::Mesh mesh;
    for (const int index : found->second.ranges) {
        const Range& range = ranges[index];
        Rml::ElementText* text = textOf(range.text);
        if (!text || range.toLine >= lineCount(*text))
            continue;
        for (int line = range.fromLine; line <= range.toLine; ++line) {
            const LineBox box = highlightBox(*text, line, range.fromLine, range.fromOffset, range.toLine, range.toOffset);
            const Rml::Vector2f topLeft(std::round(box.left), std::round(box.top));
            const Rml::Vector2f bottomRight(std::round(box.right), std::round(box.bottom));
            if (bottomRight.x > topLeft.x)
                Rml::MeshUtilities::GenerateQuad(mesh, topLeft, bottomRight - topLeft, premultiplied);
        }
    }
    if (mesh.indices.empty())
        return;
    //! The geometry lives until the next frame, since the renderer frees a released geometry at once.
    found->second.geometry = element.GetRenderManager()->MakeGeometry(std::move(mesh));
    found->second.geometry.Render({});
}

void TextSelection::copy() const {
    Rml::String result;
    const Rml::Element* lastBlock = nullptr;
    for (const Range& range : ranges) {
        Rml::ElementText* text = textOf(range.text);
        if (!text || range.toLine >= lineCount(*text))
            continue;
        const Rml::Element* block = blockOf(*text);
        if (lastBlock && block != lastBlock)
            result += '\n';
        lastBlock = block;
        const bool newlines = preservesNewlines(*text);
        for (int line = range.fromLine; line <= range.toLine; ++line) {
            const Rml::String& entry = text->GetLines()[line].text;
            if (line > range.fromLine && newlines)
                result += '\n';
            else if (line > range.fromLine && !result.empty() && !std::isspace(static_cast<unsigned char>(result.back())))
                result += ' ';
            const size_t from = line == range.fromLine ? std::min(static_cast<size_t>(range.fromOffset), entry.size()) : 0;
            const size_t to = line == range.toLine ? std::min(static_cast<size_t>(range.toOffset), entry.size()) : entry.size();
            if (to > from)
                result.append(entry, from, to - from);
        }
    }
    Rml::GetSystemInterface()->SetClipboardText(result);
}

}
