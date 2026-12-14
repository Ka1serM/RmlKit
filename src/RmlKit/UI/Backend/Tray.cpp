#include "RmlKit/UI/Backend/Tray.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include <SDL3/SDL_error.h>
#include <plutovg.h>

#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Backend/EmbeddedResources.h"
#include "RmlKit/UI/Backend/Fatal.h"

#if PLATFORM_LINUX
#include <dlfcn.h>
#endif

namespace RmlKit::UI {

namespace {

constexpr int iconSize = 64;
constexpr const char* badgeFont = "UI/RmlKit/Fonts/Inter-Bold.ttf";

void SDLCALL runEntry(void* userdata, SDL_TrayEntry*) {
    Dispatcher::postUi([action = static_cast<const TrayEntry*>(userdata)->action] {
        action();
    });
}

}

void Tray::ImageDeleter::operator()(plutovg_surface* image) const {
    plutovg_surface_destroy(image);
}

void Tray::FontDeleter::operator()(plutovg_font_face* font) const {
    plutovg_font_face_destroy(font);
}

Tray::Tray(const std::string_view png, Rml::String tooltip)
    : image(plutovg_surface_load_from_image_data(png.data(), static_cast<int>(png.size()))), tooltip(std::move(tooltip)) {
    if (!image)
        fatal("The tray icon is not a PNG or JPEG image");
    const std::string_view fontData = EmbeddedResources::read(badgeFont);
    font.reset(plutovg_font_face_load_from_data(fontData.data(), static_cast<unsigned int>(fontData.size()), 0, nullptr, nullptr));
    if (!font)
        fatal(std::format("plutovg cannot load {}", badgeFont));
}

Tray::~Tray() = default;

std::expected<void, Core::Error> Tray::show() {
    if (tray)
        return {};
#if PLATFORM_LINUX
    //! SDL draws the tray menu with GTK 3, and GTK 3 cannot share a process with the GTK 4 that draws the GNOME window buttons.
    if (void* gtk4 = dlopen("libgtk-4.so.1", RTLD_LAZY | RTLD_NOLOAD)) {
        dlclose(gtk4);
        return Core::fail("tray", "The system tray needs GTK 3, but GTK 4 drew the window buttons; set AppIdentity::tray.");
    }
#endif
    const auto icon = drawIcon();
    tray.reset(SDL_CreateTray(icon.get(), tooltip.c_str()));
    if (!tray)
        return Core::fail("tray", std::format("The system tray is not available: {}", SDL_GetError()));
    fillMenu();
    return {};
}

void Tray::hide() {
    tray.reset();
}

void Tray::setMenu(std::vector<TrayEntry> entries) {
    this->entries = std::move(entries);
    if (tray)
        fillMenu();
}

void Tray::setBadge(const int count) {
    if (count == badge)
        return;
    badge = count;
    if (tray)
        SDL_SetTrayIcon(tray.get(), drawIcon().get());
}

void Tray::fillMenu() {
    SDL_TrayMenu* menu = SDL_GetTrayMenu(tray.get());
    if (!menu)
        menu = SDL_CreateTrayMenu(tray.get());
    if (!menu)
        fatal(std::format("SDL_CreateTrayMenu failed: {}", SDL_GetError()));
    int count = 0;
    const SDL_TrayEntry** old = SDL_GetTrayEntries(menu, &count);
    const std::vector<const SDL_TrayEntry*> removed(old, old + count);
    for (const SDL_TrayEntry* entry : removed)
        SDL_RemoveTrayEntry(const_cast<SDL_TrayEntry*>(entry));
    for (TrayEntry& entry : entries) {
        const SDL_TrayEntryFlags flags = entry.checked ? SDL_TRAYENTRY_CHECKBOX : SDL_TRAYENTRY_BUTTON;
        SDL_TrayEntry* added = SDL_InsertTrayEntryAt(menu, -1, entry.label.empty() ? nullptr : entry.label.c_str(), flags);
        if (!added)
            fatal(std::format("SDL_InsertTrayEntryAt failed: {}", SDL_GetError()));
        if (entry.checked)
            SDL_SetTrayEntryChecked(added, *entry.checked);
        if (!entry.label.empty())
            SDL_SetTrayEntryCallback(added, runEntry, &entry);
    }
}

std::unique_ptr<SDL_Surface, Tray::SurfaceDeleter> Tray::drawIcon() const {
    const std::unique_ptr<plutovg_surface, ImageDeleter> canvasSurface(plutovg_surface_create(iconSize, iconSize));
    plutovg_canvas_t* canvas = plutovg_canvas_create(canvasSurface.get());
    const float scale =
        static_cast<float>(iconSize) / static_cast<float>(std::max(plutovg_surface_get_width(image.get()), plutovg_surface_get_height(image.get())));
    plutovg_canvas_save(canvas);
    plutovg_canvas_scale(canvas, scale, scale);
    plutovg_canvas_set_texture(canvas, image.get(), PLUTOVG_TEXTURE_TYPE_PLAIN, 1.0f, nullptr);
    plutovg_canvas_paint(canvas);
    plutovg_canvas_restore(canvas);
    if (badge > 0) {
        const std::string text = badge > 99 ? "99+" : std::to_string(badge);
        constexpr float radius = iconSize * 0.3f;
        constexpr float center = iconSize - radius;
        plutovg_canvas_set_rgba(canvas, 0.86f, 0.15f, 0.15f, 1.0f);
        plutovg_canvas_circle(canvas, center, radius, radius);
        plutovg_canvas_fill(canvas);
        plutovg_canvas_set_font(canvas, font.get(), text.size() > 2 ? radius * 0.9f : radius * 1.3f);
        plutovg_rect_t extents;
        plutovg_canvas_text_extents(canvas, text.data(), static_cast<int>(text.size()), PLUTOVG_TEXT_ENCODING_UTF8, &extents);
        plutovg_canvas_set_rgba(canvas, 1.0f, 1.0f, 1.0f, 1.0f);
        plutovg_canvas_fill_text(canvas, text.data(), static_cast<int>(text.size()), PLUTOVG_TEXT_ENCODING_UTF8, center - extents.x - extents.w / 2.0f,
                                 radius - extents.y - extents.h / 2.0f);
    }
    plutovg_canvas_destroy(canvas);
    std::unique_ptr<SDL_Surface, SurfaceDeleter> icon(SDL_CreateSurface(iconSize, iconSize, SDL_PIXELFORMAT_RGBA32));
    if (!icon)
        fatal(std::format("SDL_CreateSurface failed: {}", SDL_GetError()));
    plutovg_convert_argb_to_rgba(static_cast<unsigned char*>(icon->pixels), plutovg_surface_get_data(canvasSurface.get()), iconSize, iconSize,
                                 plutovg_surface_get_stride(canvasSurface.get()));
    return icon;
}

}
