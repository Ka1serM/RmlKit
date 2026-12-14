#pragma once

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <RmlUi/Core/Types.h>
#include <SDL3/SDL_tray.h>

#include "RmlKit/Core/Error.h"

struct plutovg_surface;
struct plutovg_font_face;

namespace RmlKit::UI {

//! An entry without a label is a separator. An entry with checked shows a check box in that state.
struct TrayEntry {
    Rml::String label;
    std::function<void()> action;
    std::optional<bool> checked;
};

//! The icon of the app in the system tray, with a menu and a count on the icon. The menu runs its actions on the UI thread. Linux shows it through AppIndicator, which GNOME shows only with the AppIndicator extension.
class Tray {
public:
    Tray(std::string_view png, Rml::String tooltip);
    ~Tray();
    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;

    std::expected<void, Core::Error> show();
    void hide();
    bool isShown() const { return tray != nullptr; }
    void setMenu(std::vector<TrayEntry> entries);
    //! Draws the count in a red circle on the icon; 0 shows the plain icon.
    void setBadge(int count);
    int getBadge() const { return badge; }

private:
    struct TrayDeleter {
        void operator()(SDL_Tray* tray) const { SDL_DestroyTray(tray); }
    };
    struct SurfaceDeleter {
        void operator()(SDL_Surface* surface) const { SDL_DestroySurface(surface); }
    };
    struct ImageDeleter {
        void operator()(plutovg_surface* image) const;
    };
    struct FontDeleter {
        void operator()(plutovg_font_face* font) const;
    };

    std::unique_ptr<SDL_Surface, SurfaceDeleter> drawIcon() const;
    void fillMenu();

    std::unique_ptr<plutovg_surface, ImageDeleter> image;
    std::unique_ptr<plutovg_font_face, FontDeleter> font;
    Rml::String tooltip;
    std::vector<TrayEntry> entries;
    int badge = 0;
    std::unique_ptr<SDL_Tray, TrayDeleter> tray;
};

}
