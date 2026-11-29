#include "Look.h"

#include <format>
#include <utility>

#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Backend/Styles.h"

namespace Playground {

using RmlKit::UI::ColorScheme;
using RmlKit::UI::Styles;

Look::Look(RmlKit::UI::Model& model, std::function<void(float)> scaleChanged) : model(model), scaleChanged(std::move(scaleChanged)) {
    model.bindData([this](Rml::DataModelConstructor& constructor) {
        constructor.Bind("lookStyle", &style);
        constructor.Bind("lookScheme", &scheme);
        constructor.Bind("lookScale", &scale);
    });
    model.bindEvent("useScale", &Look::onScale, this);
    model.bindEvent("useStyle", &Look::onStyle, this);
    model.bindEvent("useScheme", &Look::onScheme, this);
    model.bindEvent("nextScheme", &Look::onNext, this);
}

void Look::onStyle(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        RmlKit::UI::fatal("useStyle takes one argument: the style");
    style = arguments[0].Get<Rml::String>();
    if (style == "html")
        Styles::use(RmlKit::UI::htmlStyles);
    else if (style == "substrate")
        Styles::use(RmlKit::UI::substrateStyles);
    else if (style == "shadcn")
        Styles::use(RmlKit::UI::shadcnStyles);
    else
        RmlKit::UI::fatal(std::format("RmlKit has no style {}", style));
    model.dirty("lookStyle");
}

void Look::onScale(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        RmlKit::UI::fatal("useScale takes one argument: the scale");
    scaleChanged(arguments[0].Get<float>());
}

void Look::showScale(const float value) {
    scale = value;
    model.dirty("lookScale");
}

void Look::onScheme(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    if (arguments.size() != 1)
        RmlKit::UI::fatal("useScheme takes one argument: the scheme");
    scheme = arguments[0].Get<Rml::String>();
    apply();
}

void Look::onNext(Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& arguments) {
    RmlKit::UI::Model::requireNoArguments(arguments, "nextScheme");
    scheme = scheme == "system" ? "light" : scheme == "light" ? "dark" : "system";
    apply();
}

void Look::apply() {
    if (scheme == "light")
        Styles::setColorScheme(ColorScheme::Light);
    else if (scheme == "dark")
        Styles::setColorScheme(ColorScheme::Dark);
    else
        Styles::setColorScheme(ColorScheme::System);
    model.dirty("lookScheme");
}

}
