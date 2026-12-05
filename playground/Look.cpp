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
    model.on("useScale", [this](const float value) { this->scaleChanged(value); });
    model.on("useStyle", [this](const Rml::String& name) { useStyle(name); });
    model.on("useScheme", [this](const Rml::String& name) { useScheme(name); });
    model.on("nextScheme", [this] { useScheme(scheme == "system" ? "light" : scheme == "light" ? "dark" : "system"); });
}

void Look::useStyle(const Rml::String& name) {
    style = name;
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

void Look::showScale(const float value) {
    scale = value;
    model.dirty("lookScale");
}

void Look::useScheme(const Rml::String& name) {
    scheme = name;
    if (scheme == "light")
        Styles::setColorScheme(ColorScheme::Light);
    else if (scheme == "dark")
        Styles::setColorScheme(ColorScheme::Dark);
    else
        Styles::setColorScheme(ColorScheme::System);
    model.dirty("lookScheme");
}

}
