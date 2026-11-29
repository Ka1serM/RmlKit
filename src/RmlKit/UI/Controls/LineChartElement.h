#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Geometry.h>

namespace RmlKit::UI {

struct LinePoint {
    float x = 0.0f;
    float y = 0.0f;
};

//! <line-chart scale="linear|log" smoothing="0..0.99">: series of points with x in rising order, drawn with ticks and a hover readout; smoothing draws an EMA, weighted per x unit, over the faint raw line.
class LineChartElement final : public Rml::Element, private Rml::EventListener {
public:
    explicit LineChartElement(const Rml::String& tag);
    ~LineChartElement() override;

    void setSeries(std::size_t index, Rml::String name, std::vector<LinePoint> points, std::optional<Rml::Colourb> colour = std::nullopt);
    void append(std::size_t index, LinePoint point);
    void clear();

protected:
    void OnUpdate() override;
    void OnRender() override;
    void OnResize() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;
    void OnPropertyChange(const Rml::PropertyIdSet& changedProperties) override;

private:
    struct Series {
        Rml::String name;
        Rml::Colourb colour;
        std::vector<LinePoint> points;
        std::vector<float> smoothed;
        float average = 0.0f;
        float weight = 0.0f;
        float lastX = 0.0f;
    };

    struct Tick {
        float value = 0.0f;
        Rml::String text;
        float width = 0.0f;
        float at = 0.0f;
    };

    struct Frame {
        Rml::Vector2f size;
        Rml::Vector2f origin;
        Rml::Vector2f extent;
        float xMin = 0.0f;
        float xMax = 1.0f;
        float yMin = 0.0f;
        float yMax = 1.0f;
        std::vector<Tick> xTicks;
        std::vector<Tick> yTicks;
    };

    //! Mouse moves have no default action in RmlUi, so the chart listens to itself for the hover.
    void ProcessEvent(Rml::Event& event) override;
    void changed();
    float step(Series& target, LinePoint point) const;
    void smooth(Series& target) const;
    float project(float y) const;
    Rml::Vector2f toScreen(float x, float y) const;
    void computeFrame();
    void showLabels();
    void showReadout();
    Rml::Mesh makeMesh() const;

    std::vector<Series> series;
    Frame frame;
    std::optional<Rml::Geometry> geometry;
    std::vector<Rml::Element*> labels;
    Rml::Element* readout = nullptr;
    std::optional<float> hover;
    bool logScale = false;
    float smoothing = 0.0f;
    bool dirty = true;
    bool readoutDirty = true;
};

}
