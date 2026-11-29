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
inline constexpr const char* htmlStyles[] = {"UI/RmlKit/Styles/html.rcss", "UI/RmlKit/Styles/blocks.rcss", "UI/RmlKit/Styles/utilities.rcss"};
//! Substrate UI, the default style library: a denser variant of shadcn on pure black, in the order its sheets apply.
inline constexpr const char* substrateStyles[] = {"UI/RmlKit/Styles/base.rcss", "UI/RmlKit/Styles/components.rcss", "UI/RmlKit/Styles/blocks.rcss", "UI/RmlKit/Styles/substrate.rcss", "UI/RmlKit/Styles/utilities.rcss"};
//! The shadcn style library, in the order its sheets apply.
inline constexpr const char* shadcnStyles[] = {"UI/RmlKit/Styles/base.rcss", "UI/RmlKit/Styles/components.rcss", "UI/RmlKit/Styles/blocks.rcss", "UI/RmlKit/Styles/shadcn.rcss", "UI/RmlKit/Styles/utilities.rcss"};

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
    static bool isLight();
    static void applyColorScheme(Rml::Context& context);

private:
    static Styles& getInstance();

    int GetEventClasses() override;
    void OnDocumentLoad(Rml::ElementDocument* document) override;
    void OnDocumentUnload(Rml::ElementDocument* document) override;

    void apply(Rml::ElementDocument& document, const Rml::StyleSheetContainer* own) const;

    static inline Styles* instance = nullptr;

    std::vector<Rml::String> library{std::begin(substrateStyles), std::end(substrateStyles)};
    //! What each document links itself; null when it links nothing.
    std::unordered_map<Rml::ElementDocument*, Rml::SharedPtr<Rml::StyleSheetContainer>> documents;
    ColorScheme scheme = ColorScheme::System;
};

}
