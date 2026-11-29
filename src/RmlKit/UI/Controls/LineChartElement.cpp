#include "RmlKit/UI/Controls/LineChartElement.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Math.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/RenderManager.h>

namespace RmlKit::UI {

namespace {

struct Column {
    float x = 0.0f;
    float top = 0.0f;
    float bottom = 0.0f;
};

const std::array palette = {Rml::Colourb(0x2b, 0x7f, 0xff), Rml::Colourb(0x8e, 0xc5, 0xff), Rml::Colourb(0x15, 0x5d, 0xfc), Rml::Colourb(0x14, 0x47, 0xe6),
                                Rml::Colourb(0x19, 0x3c, 0xb8)};

float niceStep(const float raw) {
    const float power = std::pow(10.0f, std::floor(std::log10(raw)));
    const float fraction = raw / power;
    if (fraction <= 1.0f)
        return power;
    if (fraction <= 2.0f)
        return 2.0f * power;
    if (fraction <= 5.0f)
        return 5.0f * power;
    return 10.0f * power;
}

Rml::String compact(const float value) {
    if (std::abs(value) >= 1e6f)
        return std::format("{:g}M", value / 1e6f);
    if (std::abs(value) >= 1e3f)
        return std::format("{:g}k", value / 1e3f);
    return std::format("{:g}", value);
}

Rml::String hexOf(const Rml::Colourb colour) {
    return std::format("#{:02x}{:02x}{:02x}", colour.red, colour.green, colour.blue);
}

Rml::Vector2f normalised(const Rml::Vector2f vector) {
    const float length = vector.Magnitude();
    return length > 0.0f ? vector / length : Rml::Vector2f(1.0f, 0.0f);
}

void addLine(Rml::Mesh& mesh, const Rml::Vector2f from, const Rml::Vector2f to, const float width, const Rml::ColourbPremultiplied colour) {
    const Rml::Vector2f along = normalised(to - from);
    const Rml::Vector2f side = Rml::Vector2f(-along.y, along.x) * (width / 2.0f);
    const int first = static_cast<int>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(), {{from + side, colour}, {from - side, colour}, {to + side, colour}, {to - side, colour}});
    mesh.indices.insert(mesh.indices.end(), {first, first + 1, first + 2, first + 2, first + 1, first + 3});
}

//! Each corner moves out along the mean normal of its two segments, so the line keeps its width through a turn, up to twice the width at a sharp turn.
void addPolyline(Rml::Mesh& mesh, const std::vector<Rml::Vector2f>& points, const float width, const Rml::ColourbPremultiplied colour) {
    if (points.size() < 2)
        return;
    const float half = width / 2.0f;
    const int first = static_cast<int>(mesh.vertices.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Rml::Vector2f before = normalised(i == 0 ? points[1] - points[0] : points[i] - points[i - 1]);
        const Rml::Vector2f after = i + 1 == points.size() ? before : normalised(points[i + 1] - points[i]);
        Rml::Vector2f tangent = before + after;
        tangent = tangent.SquaredMagnitude() > 1e-6f ? tangent.Normalise() : before;
        const Rml::Vector2f normal(-tangent.y, tangent.x);
        const float cosine = std::abs(normal.DotProduct(Rml::Vector2f(-before.y, before.x)));
        const Rml::Vector2f side = normal * std::min(half / std::max(cosine, 1e-3f), 2.0f * half);
        mesh.vertices.push_back({points[i] + side, colour});
        mesh.vertices.push_back({points[i] - side, colour});
    }
    for (int i = 0; i + 1 < static_cast<int>(points.size()); ++i) {
        const int at = first + 2 * i;
        mesh.indices.insert(mesh.indices.end(), {at, at + 1, at + 2, at + 2, at + 1, at + 3});
    }
}

//! The band keeps at least the line width, so a quiet stretch still reads as a line.
void addBand(Rml::Mesh& mesh, const std::vector<Column>& columns, const float width, const Rml::ColourbPremultiplied colour) {
    if (columns.size() < 2)
        return;
    const int first = static_cast<int>(mesh.vertices.size());
    for (const Column& column : columns) {
        const float middle = (column.top + column.bottom) / 2.0f;
        const float half = std::max((column.bottom - column.top) / 2.0f, 0.0f) + width / 2.0f;
        mesh.vertices.push_back({{column.x, middle - half}, colour});
        mesh.vertices.push_back({{column.x, middle + half}, colour});
    }
    for (int i = 0; i + 1 < static_cast<int>(columns.size()); ++i) {
        const int at = first + 2 * i;
        mesh.indices.insert(mesh.indices.end(), {at, at + 1, at + 2, at + 2, at + 1, at + 3});
    }
}

void addDot(Rml::Mesh& mesh, const Rml::Vector2f center, const float radius, const Rml::ColourbPremultiplied colour) {
    constexpr int segments = 16;
    const int first = static_cast<int>(mesh.vertices.size());
    mesh.vertices.push_back({center, colour});
    for (int i = 0; i < segments; ++i) {
        const float angle = 2.0f * Rml::Math::RMLUI_PI * static_cast<float>(i) / segments;
        mesh.vertices.push_back({center + Rml::Vector2f(std::cos(angle), std::sin(angle)) * radius, colour});
    }
    for (int i = 0; i < segments; ++i)
        mesh.indices.insert(mesh.indices.end(), {first, first + 1 + i, first + 1 + (i + 1) % segments});
}

std::size_t nearest(const std::vector<LinePoint>& points, const float x) {
    const auto found = std::ranges::lower_bound(points, x, {}, &LinePoint::x);
    if (found == points.end())
        return points.size() - 1;
    if (found == points.begin())
        return 0;
    const auto index = static_cast<std::size_t>(found - points.begin());
    return x - points[index - 1].x < found->x - x ? index - 1 : index;
}

}

LineChartElement::LineChartElement(const Rml::String& tag) : Rml::Element(tag) {
    AddEventListener(Rml::EventId::Mousemove, this);
    AddEventListener(Rml::EventId::Mouseout, this);
}

LineChartElement::~LineChartElement() {
    RemoveEventListener(Rml::EventId::Mousemove, this);
    RemoveEventListener(Rml::EventId::Mouseout, this);
}

void LineChartElement::setSeries(const std::size_t index, Rml::String name, std::vector<LinePoint> points, const std::optional<Rml::Colourb> colour) {
    if (series.size() <= index)
        series.resize(index + 1);
    Series& target = series[index];
    target.name = std::move(name);
    target.colour = colour.value_or(palette[index % palette.size()]);
    target.points = std::move(points);
    smooth(target);
    changed();
}

void LineChartElement::append(const std::size_t index, const LinePoint point) {
    if (series.size() <= index)
        setSeries(index, std::format("Series {}", index + 1), {});
    Series& target = series[index];
    if (target.points.empty())
        target.lastX = point.x - 1.0f;
    target.points.push_back(point);
    target.smoothed.push_back(step(target, point));
    changed();
}

void LineChartElement::clear() {
    series.clear();
    changed();
}

void LineChartElement::changed() {
    dirty = true;
    if (Rml::Context* context = GetContext())
        context->RequestNextUpdate(0.0);
}

//! The weight applies once per x unit, so a series logged every 50 steps smooths over as many steps as one logged every step; dividing by the gathered weight keeps the first points from leaning toward zero.
float LineChartElement::step(Series& target, const LinePoint point) const {
    const float keep = std::pow(smoothing, std::max(point.x - target.lastX, 0.0f));
    target.lastX = point.x;
    target.average = target.average * keep + (1.0f - keep) * point.y;
    target.weight = target.weight * keep + (1.0f - keep);
    return smoothing <= 0.0f || target.weight <= 0.0f ? point.y : target.average / target.weight;
}

void LineChartElement::smooth(Series& target) const {
    target.average = 0.0f;
    target.weight = 0.0f;
    target.lastX = target.points.empty() ? 0.0f : target.points.front().x - 1.0f;
    target.smoothed.clear();
    target.smoothed.reserve(target.points.size());
    for (const LinePoint& point : target.points)
        target.smoothed.push_back(step(target, point));
}

float LineChartElement::project(const float y) const {
    return logScale ? std::log10(y) : y;
}

Rml::Vector2f LineChartElement::toScreen(const float x, const float y) const {
    const float across = (x - frame.xMin) / (frame.xMax - frame.xMin);
    const float up = (project(y) - frame.yMin) / (frame.yMax - frame.yMin);
    return frame.origin + Rml::Vector2f(across * frame.extent.x, (1.0f - up) * frame.extent.y);
}

//! Every gap comes from the chart's font: the y labels set the left gutter, a line of text sets the bottom one, and ticks keep a few lines or label widths apart.
void LineChartElement::computeFrame() {
    const float em = GetComputedValues().font_size();
    const float line = GetLineHeight();
    const auto width = [this](const Rml::String& text) { return static_cast<float>(Rml::ElementUtilities::GetStringWidth(this, text)); };
    frame.size = GetBox().GetSize(Rml::BoxArea::Content);
    float xMin = INFINITY, xMax = -INFINITY, yMin = INFINITY, yMax = -INFINITY;
    for (const Series& each : series) {
        if (each.points.empty())
            continue;
        xMin = std::min(xMin, each.points.front().x);
        xMax = std::max(xMax, each.points.back().x);
        for (const LinePoint& point : each.points)
            if (!logScale || point.y > 0.0f) {
                yMin = std::min(yMin, project(point.y));
                yMax = std::max(yMax, project(point.y));
            }
    }
    if (xMin > xMax)
        xMin = 0.0f, xMax = 1.0f;
    if (xMin == xMax)
        xMax = xMin + 1.0f;
    if (yMin > yMax)
        yMin = 0.0f, yMax = 1.0f;
    if (yMin == yMax)
        yMin -= 0.5f, yMax += 0.5f;
    const float pad = (yMax - yMin) * 0.05f;
    frame.xMin = xMin;
    frame.xMax = xMax;
    frame.yMin = yMin - pad;
    frame.yMax = yMax + pad;
    frame.origin = Rml::Vector2f(0.0f, line / 2.0f);
    frame.extent = Rml::Vector2f(1.0f, std::max(frame.size.y - frame.origin.y - line - 0.5f * em, 1.0f));

    frame.yTicks.clear();
    const float wanted = std::max(frame.extent.y / (2.5f * line), 1.0f);
    if (logScale && 3.0f * (frame.yMax - frame.yMin) > 1.5f * wanted) {
        const float every = std::ceil((frame.yMax - frame.yMin) / wanted);
        for (float decade = std::ceil(frame.yMin / every) * every; decade <= frame.yMax; decade += every)
            frame.yTicks.push_back({std::pow(10.0f, decade)});
    } else if (logScale) {
        for (float decade = std::floor(frame.yMin); decade <= frame.yMax; ++decade)
            for (const float mantissa : {1.0f, 2.0f, 5.0f})
                if (const float value = mantissa * std::pow(10.0f, decade); project(value) >= frame.yMin && project(value) <= frame.yMax)
                    frame.yTicks.push_back({value});
    } else {
        const float yStep = niceStep((frame.yMax - frame.yMin) / wanted);
        for (float y = std::ceil(frame.yMin / yStep) * yStep; y <= frame.yMax; y += yStep)
            frame.yTicks.push_back({std::abs(y) < yStep * 1e-3f ? 0.0f : y});
    }
    int decimals = 0;
    if (!logScale && frame.yTicks.size() > 1)
        decimals = std::max(0, -static_cast<int>(std::floor(std::log10(frame.yTicks[1].value - frame.yTicks[0].value) + 1e-4f)));
    float gutter = 0.0f;
    for (Tick& tick : frame.yTicks) {
        tick.text = logScale ? std::format("{:g}", tick.value) : std::format("{:.{}f}", tick.value, decimals);
        tick.width = width(tick.text);
        tick.at = toScreen(frame.xMin, tick.value).y;
        gutter = std::max(gutter, tick.width);
    }

    const float widest = std::max(width(compact(xMin)), width(compact(xMax)));
    frame.origin.x = gutter + 0.75f * em;
    frame.extent.x = std::max(frame.size.x - frame.origin.x - widest / 2.0f, 1.0f);
    frame.xTicks.clear();
    const float xStep = niceStep((xMax - xMin) / std::max(frame.extent.x / (widest + 3.0f * em), 1.0f));
    for (float x = std::ceil(xMin / xStep) * xStep; x <= xMax + xStep * 1e-3f; x += xStep) {
        Tick& tick = frame.xTicks.emplace_back(Tick{x});
        tick.text = compact(x);
        tick.width = width(tick.text);
        tick.at = toScreen(x, logScale ? 1.0f : 0.0f).x;
    }
}

void LineChartElement::showLabels() {
    for (Rml::Element* label : labels)
        RemoveChild(label);
    labels.clear();
    const float em = GetComputedValues().font_size();
    const float line = GetLineHeight();
    const Rml::Vector2f inset(GetBox().GetEdge(Rml::BoxArea::Padding, Rml::BoxEdge::Left), GetBox().GetEdge(Rml::BoxArea::Padding, Rml::BoxEdge::Top));
    const auto add = [&](const Tick& tick, const float left, const float top) {
        Rml::Element* label = AppendChild(GetOwnerDocument()->CreateElement("div"));
        label->SetClass("line-chart-label", true);
        label->SetInnerRML(tick.text);
        label->SetProperty("left", std::format("{}px", left + inset.x));
        label->SetProperty("top", std::format("{}px", top + inset.y));
        labels.push_back(label);
    };
    for (const Tick& tick : frame.yTicks)
        add(tick, frame.origin.x - 0.5f * em - tick.width, tick.at - line / 2.0f);
    for (const Tick& tick : frame.xTicks)
        add(tick, tick.at - tick.width / 2.0f, frame.origin.y + frame.extent.y + 0.5f * em);
}

void LineChartElement::showReadout() {
    if (!hover || series.empty() || series.front().points.empty()) {
        readout->SetProperty("display", "none");
        return;
    }
    const float x = frame.xMin + (*hover - frame.origin.x) / frame.extent.x * (frame.xMax - frame.xMin);
    const Series& lead = series.front();
    Rml::String text = std::format("<div class=\"line-chart-step\">Step {:g}</div>", lead.points[nearest(lead.points, x)].x);
    for (const Series& each : series)
        if (!each.points.empty())
            text += std::format("<div class=\"line-chart-value\"><span class=\"line-chart-key\" style=\"background-color: {}\"></span><span>{}</span><span class=\"line-chart-number\">{:.4g}</span></div>",
                                hexOf(each.colour), each.name, each.smoothed[nearest(each.points, x)]);
    readout->SetInnerRML(text);
    readout->RemoveProperty("display");
    const float em = GetComputedValues().font_size();
    const bool left = *hover > frame.origin.x + frame.extent.x / 2.0f;
    readout->SetProperty(left ? "right" : "left", std::format("{}px", left ? frame.size.x - *hover + em : *hover + em));
    readout->RemoveProperty(left ? "left" : "right");
    readout->SetProperty("top", std::format("{}px", frame.origin.y));
}

//! Points that fall in one pixel column shrink to their first, lowest, highest and last; when most columns hold more than one point, the run draws as a band from lowest to highest, so its faint colour does not add up where the line folds back.
Rml::Mesh LineChartElement::makeMesh() const {
    const float dp = GetContext()->GetDensityIndependentPixelRatio();
    const Rml::ComputedValues& computed = GetComputedValues();
    const float opacity = computed.opacity();
    const Rml::Colourb text = computed.color();
    Rml::Mesh mesh;
    const Rml::ColourbPremultiplied grid = Rml::Colourb(text.red, text.green, text.blue, 36).ToPremultiplied(opacity);
    for (const Tick& tick : frame.yTicks) {
        const float y = std::floor(tick.at) + 0.5f;
        addLine(mesh, {frame.origin.x, y}, {frame.origin.x + frame.extent.x, y}, 1.0f, grid);
    }
    const auto draw = [&](const Series& each, const bool raw, const float alpha, const float width) {
        std::vector<Rml::Vector2f> points;
        std::vector<Column> columns;
        std::array<std::size_t, 4> bucket{};
        int column = INT32_MIN;
        const auto value = [&](const std::size_t i) { return raw ? each.points[i].y : each.smoothed[i]; };
        const auto flush = [&] {
            if (column == INT32_MIN)
                return;
            columns.push_back({static_cast<float>(column) + 0.5f, toScreen(each.points[bucket[2]].x, value(bucket[2])).y,
                               toScreen(each.points[bucket[1]].x, value(bucket[1])).y});
            std::array<std::size_t, 4> order = bucket;
            std::ranges::sort(order);
            for (std::size_t k = 0; k < order.size(); ++k)
                if (k == 0 || order[k] != order[k - 1])
                    points.push_back(toScreen(each.points[order[k]].x, value(order[k])));
        };
        std::size_t drawn = 0;
        for (std::size_t i = 0; i < each.points.size(); ++i) {
            if (logScale && value(i) <= 0.0f)
                continue;
            ++drawn;
            const int at = static_cast<int>(std::floor(toScreen(each.points[i].x, 1.0f).x));
            if (at != column) {
                flush();
                column = at;
                bucket = {i, i, i, i};
                continue;
            }
            bucket[1] = value(i) < value(bucket[1]) ? i : bucket[1];
            bucket[2] = value(i) > value(bucket[2]) ? i : bucket[2];
            bucket[3] = i;
        }
        flush();
        const Rml::ColourbPremultiplied colour =
            Rml::Colourb(each.colour.red, each.colour.green, each.colour.blue, static_cast<Rml::byte>(alpha * 255.0f)).ToPremultiplied(opacity);
        if (drawn > 2 * columns.size())
            addBand(mesh, columns, width * dp, colour);
        else
            addPolyline(mesh, points, width * dp, colour);
    };
    for (const Series& each : series) {
        if (smoothing > 0.0f)
            draw(each, true, 0.25f, 1.5f);
        draw(each, smoothing <= 0.0f, 1.0f, smoothing > 0.0f ? 2.0f : 1.5f);
    }
    if (!hover)
        return mesh;
    const float x = std::floor(*hover) + 0.5f;
    addLine(mesh, {x, frame.origin.y}, {x, frame.origin.y + frame.extent.y}, 1.0f, Rml::Colourb(text.red, text.green, text.blue, 90).ToPremultiplied(opacity));
    const float dataX = frame.xMin + (*hover - frame.origin.x) / frame.extent.x * (frame.xMax - frame.xMin);
    for (const Series& each : series) {
        if (each.points.empty())
            continue;
        const std::size_t i = nearest(each.points, dataX);
        if (logScale && each.smoothed[i] <= 0.0f)
            continue;
        addDot(mesh, toScreen(each.points[i].x, each.smoothed[i]), 3.5f * dp, each.colour.ToPremultiplied(opacity));
    }
    return mesh;
}

//! Ticks and labels follow the data in the same update; a resize shows in the next one, since layout runs after the update.
void LineChartElement::OnUpdate() {
    if (!readout && GetOwnerDocument()) {
        readout = AppendChild(GetOwnerDocument()->CreateElement("div"));
        readout->SetClass("tooltip", true);
        readout->SetClass("line-chart-readout", true);
        readout->SetProperty("display", "none");
    }
    if (!readout)
        return;
    if (dirty) {
        dirty = false;
        computeFrame();
        geometry.reset();
        showLabels();
        readoutDirty = true;
    }
    if (!readoutDirty)
        return;
    readoutDirty = false;
    showReadout();
}

void LineChartElement::OnRender() {
    if (frame.size != GetBox().GetSize(Rml::BoxArea::Content)) {
        computeFrame();
        geometry.reset();
        changed();
    }
    if (!geometry)
        geometry = GetRenderManager()->MakeGeometry(makeMesh());
    geometry->Render(GetAbsoluteOffset(Rml::BoxArea::Content));
}

void LineChartElement::OnResize() {
    changed();
}

void LineChartElement::OnAttributeChange(const Rml::ElementAttributes& changedAttributes) {
    Rml::Element::OnAttributeChange(changedAttributes);
    if (changedAttributes.find("scale") != changedAttributes.end())
        logScale = GetAttribute<Rml::String>("scale", "") == "log";
    if (changedAttributes.find("smoothing") != changedAttributes.end()) {
        smoothing = std::clamp(GetAttribute("smoothing", 0.0f), 0.0f, 0.99f);
        for (Series& each : series)
            smooth(each);
    }
    changed();
}

void LineChartElement::OnPropertyChange(const Rml::PropertyIdSet& changedProperties) {
    Rml::Element::OnPropertyChange(changedProperties);
    if (changedProperties.Contains(Rml::PropertyId::FontSize) || changedProperties.Contains(Rml::PropertyId::FontFamily) ||
        changedProperties.Contains(Rml::PropertyId::LineHeight))
        changed();
    if (changedProperties.Contains(Rml::PropertyId::Color) || changedProperties.Contains(Rml::PropertyId::Opacity))
        geometry.reset();
}

void LineChartElement::ProcessEvent(Rml::Event& event) {
    if (event.GetTargetElement() != this)
        return;
    if (event == Rml::EventId::Mousemove) {
        const float x = event.GetParameter("mouse_x", 0.0f) - GetAbsoluteOffset(Rml::BoxArea::Content).x;
        hover = std::clamp(x, frame.origin.x, frame.origin.x + frame.extent.x);
    } else if (event == Rml::EventId::Mouseout) {
        hover.reset();
    } else {
        return;
    }
    geometry.reset();
    readoutDirty = true;
    GetContext()->RequestNextUpdate(0.0);
}

}
