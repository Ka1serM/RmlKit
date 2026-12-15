#pragma once

#include <iterator>
#include <span>
#include <unordered_map>
#include <vector>

#include <RmlUi/Core/Plugin.h>
#include <RmlUi/Core/Types.h>

namespace Rml {
class Context;
class ElementDocument;
class StyleSheetContainer;
}

namespace RmlKit::UI {

enum class ColorScheme { System, Light, Dark };

//! What a browser shows for HTML without a style sheet.
inline constexpr const char* htmlStyles[] = {"UI/RmlKit/Styles/html.rcss", "UI/RmlKit/Styles/blocks.rcss"};
//! Substrate UI, the default style library: a denser variant of shadcn on pure black, in the order its sheets apply.
inline constexpr const char* substrateStyles[] = {"UI/RmlKit/Styles/base.rcss", "UI/RmlKit/Styles/components.rcss", "UI/RmlKit/Styles/blocks.rcss",
                                                  "UI/RmlKit/Styles/substrate.rcss"};
//! The shadcn style library, in the order its sheets apply.
inline constexpr const char* shadcnStyles[] = {"UI/RmlKit/Styles/base.rcss", "UI/RmlKit/Styles/components.rcss", "UI/RmlKit/Styles/blocks.rcss",
                                               "UI/RmlKit/Styles/shadcn.rcss"};

//! The utility classes, which every document gets last, so a utility on an element wins over the classes of the library and the app.
inline constexpr const char* utilityStyles = "UI/RmlKit/Styles/utilities.rcss";

//! The window, its title bar and its buttons, which every style library gets after its own sheets.
inline constexpr const char* windowStyles[] = {"UI/RmlKit/Styles/window.rcss", "UI/RmlKit/Styles/window-buttons.rcss", "UI/Platform/WindowButtons/style.rcss"};

//! The sheets below those a document links. RmlUi has no cascade origins, so a style library replaces the HTML defaults instead of layering on them.
class Styles final : private Rml::Plugin {
public:
    Styles();
    ~Styles() override;
    Styles(const Styles&) = delete;
    Styles& operator=(const Styles&) = delete;

    //! Replaces the sheets of every open and later document, which are substrateStyles until the first call.
    static void use(std::span<const char* const> paths);
    //! Sheets read the scheme as RmlUi's @media (theme: light) and (theme: dark).
    static void setColorScheme(ColorScheme scheme);
    static void systemThemeChanged();
    static bool isLight();

private:
    static Styles& getInstance();

    void applyColorScheme();

    int GetEventClasses() override;
    void OnContextCreate(Rml::Context* context) override;
    void OnContextDestroy(Rml::Context* context) override;
    void OnDocumentLoad(Rml::ElementDocument* document) override;
    void OnDocumentUnload(Rml::ElementDocument* document) override;

    void apply(Rml::ElementDocument& document, const Rml::StyleSheetContainer* own) const;

    static inline Styles* instance = nullptr;

    std::vector<Rml::String> library{std::begin(substrateStyles), std::end(substrateStyles)};
    //! What each document links itself; null when it links nothing.
    std::unordered_map<Rml::ElementDocument*, Rml::SharedPtr<Rml::StyleSheetContainer>> documents;
    std::vector<Rml::Context*> contexts;
    ColorScheme scheme = ColorScheme::System;
    bool light = false;
};

}
