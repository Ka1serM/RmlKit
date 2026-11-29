#pragma once

#include <random>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/EventListener.h>

#include "RmlKit/UI/Controls/LineChartElement.h"
#include "RmlKit/UI/Models/Model.h"

namespace Playground {

struct TrainingModel {
    bool logScale = true;
    float smoothing = 0.9f;
};

//! A made-up training run for the line chart: a noisy train loss every step and a validation loss every 50 steps.
class Training final : private Rml::EventListener {
public:
    Training(RmlKit::UI::Model& model, Rml::Context& context);
    Training(const Training&) = delete;
    Training& operator=(const Training&) = delete;
    ~Training() override;

private:
    static constexpr int validationEvery = 50;

    void ProcessEvent(Rml::Event& event) override;
    void onRun(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void onReset(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments);
    void restart();
    void run(int steps);

    Rml::Context& context;
    TrainingModel training;
    RmlKit::UI::LineChartElement* chart = nullptr;
    std::mt19937 random;
    int step = 0;
};

}
