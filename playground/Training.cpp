#include "Training.h"

#include <cmath>

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace Playground {

namespace {

constexpr int firstSteps = 3000;
constexpr int runSteps = 200;

float lossAt(const int step) {
    const float x = static_cast<float>(step);
    return 0.12f + 2.2f * std::exp(-x / 700.0f) + 0.6f * std::exp(-x / 60.0f);
}

}

Training::Training(RmlKit::UI::Model& model, Rml::Context& context) : context(context) {
    context.AddEventListener("show", this, true);
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        auto fields = constructor.RegisterStruct<TrainingModel>();
        fields.RegisterMember("logScale", &TrainingModel::logScale);
        fields.RegisterMember("smoothing", &TrainingModel::smoothing);
        constructor.Bind("training", &training);
    });
    model.bindEvent("trainingRun", &Training::onRun, this);
    model.bindEvent("trainingReset", &Training::onReset, this);
}

Training::~Training() {
    context.RemoveEventListener("show", this, true);
}

void Training::ProcessEvent(Rml::Event& event) {
    if (chart || event.GetTargetElement()->GetId() != "charts")
        return;
    Rml::Element* found = event.GetTargetElement()->GetOwnerDocument()->GetElementById("training-chart");
    if (!found || found->GetTagName() != "line-chart")
        RmlKit::UI::fatal("The charts view has no line-chart with the id training-chart");
    chart = static_cast<RmlKit::UI::LineChartElement*>(found);
    restart();
}

void Training::onRun(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    RmlKit::UI::Model::requireNoArguments(arguments, "trainingRun");
    run(runSteps);
}

void Training::onReset(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    RmlKit::UI::Model::requireNoArguments(arguments, "trainingReset");
    restart();
}

void Training::restart() {
    random.seed(7);
    step = 0;
    chart->clear();
    chart->setSeries(0, "Train", {});
    chart->setSeries(1, "Validation", {});
    run(firstSteps);
}

//! The train loss has a spread of about 12% around its curve and a rare spike; the validation loss sits a little higher with less noise.
void Training::run(const int steps) {
    std::lognormal_distribution<float> noise(0.0f, 0.12f);
    std::lognormal_distribution<float> quiet(0.0f, 0.03f);
    std::uniform_real_distribution<float> chance(0.0f, 1.0f);
    for (int end = step + steps; step < end; ++step) {
        const float spike = chance(random) < 0.003f ? 2.5f : 1.0f;
        chart->append(0, {static_cast<float>(step), lossAt(step) * noise(random) * spike});
        if (step % validationEvery == 0)
            chart->append(1, {static_cast<float>(step), (lossAt(step) + 0.05f) * 1.08f * quiet(random)});
    }
}

}
