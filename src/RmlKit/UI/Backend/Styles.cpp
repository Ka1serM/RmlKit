#include "RmlKit/UI/Backend/Styles.h"

#include <format>
#include <memory>
#include <utility>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {

namespace {

Rml::SharedPtr<Rml::StyleSheetContainer> load(const Rml::String& path) {
    Rml::SharedPtr<Rml::StyleSheetContainer> sheet = Rml::Factory::InstanceStyleSheetFile(path);
    if (!sheet)
        fatal(std::format("RmlUi cannot load {}", path));
    return sheet;
}

bool resolvesLight(const ColorScheme scheme) {
    if (scheme == ColorScheme::System)
        return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_LIGHT;
    return scheme == ColorScheme::Light;
}

void activateScheme(Rml::Context& context, const bool light) {
    context.ActivateTheme("light", light);
    context.ActivateTheme("dark", !light);
}
}

Styles::Styles() {
    if (instance)
        fatal("The styles already exist");
    instance = this;
#ifdef RMLKIT_SCHEME
    scheme = ColorScheme::RMLKIT_SCHEME;
#endif
    light = resolvesLight(scheme);
    Rml::RegisterPlugin(this);
}

Styles::~Styles() {
    Rml::UnregisterPlugin(this);
    instance = nullptr;
}

Styles& Styles::getInstance() {
    if (!instance)
        fatal("The styles do not exist");
    return *instance;
}

void Styles::use(const std::span<const char* const> paths) {
    Styles& styles = getInstance();
    styles.library.assign(paths.begin(), paths.end());
    for (const auto& [document, own] : styles.documents)
        styles.apply(*document, own.get());
}

void Styles::setColorScheme(const ColorScheme scheme) {
    Styles& styles = getInstance();
    styles.scheme = scheme;
    styles.applyColorScheme();
}

void Styles::systemThemeChanged() {
    getInstance().applyColorScheme();
}

bool Styles::isLight() {
    return getInstance().light;
}

void Styles::applyColorScheme() {
    const bool next = resolvesLight(scheme);
    if (next == light)
        return;
    light = next;
    for (Rml::Context* context : contexts)
        activateScheme(*context, light);
}

int Styles::GetEventClasses() {
    return EVT_BASIC | EVT_DOCUMENT;
}

void Styles::OnContextCreate(Rml::Context* context) {
    contexts.push_back(context);
    activateScheme(*context, light);
}

void Styles::OnContextDestroy(Rml::Context* context) {
    std::erase(contexts, context);
}

void Styles::OnDocumentLoad(Rml::ElementDocument* document) {
    const Rml::StyleSheetContainer* linked = document->GetStyleSheetContainer();
    Rml::SharedPtr<Rml::StyleSheetContainer> own = linked ? linked->CombineStyleSheetContainer(Rml::StyleSheetContainer()) : nullptr;
    apply(*document, own.get());
    documents.emplace(document, std::move(own));
}

void Styles::OnDocumentUnload(Rml::ElementDocument* document) {
    documents.erase(document);
}

void Styles::apply(Rml::ElementDocument& document, const Rml::StyleSheetContainer* own) const {
    const Rml::SharedPtr<Rml::StyleSheetContainer> sheet = std::make_shared<Rml::StyleSheetContainer>();
    for (const Rml::String& path : library)
        sheet->MergeStyleSheetContainer(*load(path));
    for (const char* path : windowStyles)
        sheet->MergeStyleSheetContainer(*load(path));
    if (own)
        sheet->MergeStyleSheetContainer(*own);
    sheet->MergeStyleSheetContainer(*load(utilityStyles));
    document.SetStyleSheetContainer(sheet);
}

}
