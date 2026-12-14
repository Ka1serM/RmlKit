#include "RmlKit/UI/Backend/WindowButtonLayout.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>

#if PLATFORM_LINUX
#include <csignal>
#include <cstdint>
#include <dlfcn.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include "RmlKit/UI/Backend/GlyphWindowButtons.h"
#include "RmlKit/UI/Backend/GtkWindowButtons.h"

namespace RmlKit::UI {

namespace {

//! False when GTK 4 must stay out of the process, which then draws the GTK buttons in a child process.
bool gtkInProcess = true;

#if PLATFORM_LINUX

std::filesystem::path configHome() {
    if (const char* config = std::getenv("XDG_CONFIG_HOME"); config && *config)
        return config;
    const char* home = std::getenv("HOME");
    return std::filesystem::path(home ? home : "") / ".config";
}

//! The value of a key in one section of an INI file such as kwinrc or the GTK settings.ini.
std::optional<std::string> readIni(const std::filesystem::path& path, const std::string_view section, const std::string_view key) {
    std::ifstream file(path);
    std::string line;
    bool inSection = false;
    while (std::getline(file, line)) {
        if (line.starts_with('[')) {
            inSection = line == "[" + std::string(section) + "]";
            continue;
        }
        const std::size_t equals = line.find('=');
        if (!inSection || equals == std::string::npos)
            continue;
        std::string_view name = std::string_view(line).substr(0, equals);
        while (!name.empty() && name.back() == ' ')
            name.remove_suffix(1);
        if (name != key)
            continue;
        std::string value = line.substr(equals + 1);
        value.erase(0, value.find_first_not_of(' '));
        return value;
    }
    return std::nullopt;
}

//! GSettings through a GIO loaded at run time, so the app does not link GLib; nothing is read when GIO or the schema is missing.
std::optional<std::string> readGSettings(const char* schemaId, const char* key) {
    void* gio = dlopen("libgio-2.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!gio)
        return std::nullopt;
    using SourceDefault = void* (*)();
    using SourceLookup = void* (*)(void*, const char*, int);
    using SchemaHasKey = int (*)(void*, const char*);
    using SchemaUnref = void (*)(void*);
    using SettingsNew = void* (*)(const char*);
    using GetString = char* (*)(void*, const char*);
    using Unref = void (*)(void*);
    const auto sourceDefault = reinterpret_cast<SourceDefault>(dlsym(gio, "g_settings_schema_source_get_default"));
    const auto sourceLookup = reinterpret_cast<SourceLookup>(dlsym(gio, "g_settings_schema_source_lookup"));
    const auto schemaHasKey = reinterpret_cast<SchemaHasKey>(dlsym(gio, "g_settings_schema_has_key"));
    const auto schemaUnref = reinterpret_cast<SchemaUnref>(dlsym(gio, "g_settings_schema_unref"));
    const auto settingsNew = reinterpret_cast<SettingsNew>(dlsym(gio, "g_settings_new"));
    const auto getString = reinterpret_cast<GetString>(dlsym(gio, "g_settings_get_string"));
    const auto objectUnref = reinterpret_cast<Unref>(dlsym(gio, "g_object_unref"));
    const auto gFree = reinterpret_cast<Unref>(dlsym(gio, "g_free"));
    std::optional<std::string> value;
    void* source = sourceDefault && sourceLookup && schemaHasKey && schemaUnref && settingsNew && getString && objectUnref && gFree ? sourceDefault() : nullptr;
    if (void* schema = source ? sourceLookup(source, schemaId, 1) : nullptr) {
        if (schemaHasKey(schema, key)) {
            void* settings = settingsNew(schemaId);
            char* text = getString(settings, key);
            value = text ? std::optional<std::string>(text) : std::nullopt;
            gFree(text);
            objectUnref(settings);
        }
        schemaUnref(schema);
    }
    //! GIO registers types that cannot be unregistered, so the library stays loaded.
    return value;
}

std::vector<Rml::String> parseKWinSide(const std::string_view letters) {
    std::vector<Rml::String> buttons;
    for (const char letter : letters) {
        if (letter == 'I')
            buttons.emplace_back("minimize");
        else if (letter == 'A')
            buttons.emplace_back("maximize");
        else if (letter == 'X')
            buttons.emplace_back("close");
    }
    return buttons;
}

bool desktopIs(const std::string_view name) {
    const char* desktop = std::getenv("XDG_CURRENT_DESKTOP");
    return desktop && std::string_view(desktop).find(name) != std::string_view::npos;
}

WindowButtonLayout readDesktopLayout() {
    if (desktopIs("KDE")) {
        const std::filesystem::path kwinrc = configHome() / "kwinrc";
        const std::string left = readIni(kwinrc, "org.kde.kdecoration2", "ButtonsOnLeft").value_or("MS");
        const std::string right = readIni(kwinrc, "org.kde.kdecoration2", "ButtonsOnRight").value_or("HIAX");
        return {"kde", parseKWinSide(left), parseKWinSide(right)};
    }
    if (const std::optional<std::string> layout = readGSettings("org.gnome.desktop.wm.preferences", "button-layout"))
        return parseGnomeLayout(*layout);
    if (const std::optional<std::string> layout = readIni(configHome() / "gtk-3.0" / "settings.ini", "Settings", "gtk-decoration-layout"))
        return parseGnomeLayout(*layout);
    return {"gnome", {}, {"minimize", "maximize", "close"}};
}

bool writeAll(const int fd, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const char*>(data);
    while (size > 0) {
        const ssize_t written = write(fd, bytes, size);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            return false;
        bytes += written;
        size -= static_cast<std::size_t>(written);
    }
    return true;
}

//! Reads what the child writes until it closes the pipe, or nothing once the deadline passes.
std::optional<std::string> readUntilClosed(const int fd, const int timeoutMs) {
    std::string data;
    char buffer[65536];
    const Uint64 deadline = SDL_GetTicks() + static_cast<Uint64>(timeoutMs);
    for (;;) {
        const Uint64 now = SDL_GetTicks();
        if (now >= deadline)
            return std::nullopt;
        pollfd ready{fd, POLLIN, 0};
        const int polled = poll(&ready, 1, static_cast<int>(deadline - now));
        if (polled < 0 && errno == EINTR)
            continue;
        if (polled <= 0)
            return std::nullopt;
        const ssize_t got = read(fd, buffer, sizeof(buffer));
        if (got < 0 && errno == EINTR)
            continue;
        if (got < 0)
            return std::nullopt;
        if (got == 0)
            return data;
        data.append(buffer, static_cast<std::size_t>(got));
    }
}

//! The files as a list of name length, name, size and bytes, which readFiles reads back.
std::string writeFiles(const std::map<std::string, std::string, std::less<>>& files) {
    std::string data;
    const auto put = [&](const std::uint64_t value) { data.append(reinterpret_cast<const char*>(&value), sizeof(value)); };
    for (const auto& [name, bytes] : files) {
        put(name.size());
        data += name;
        put(bytes.size());
        data += bytes;
    }
    return data;
}

std::optional<GtkWindowButtons> readFiles(const std::string_view data) {
    GtkWindowButtons buttons;
    std::size_t at = 0;
    const auto take = [&](const std::size_t size) -> std::optional<std::string_view> {
        if (data.size() - at < size)
            return std::nullopt;
        const std::string_view part = data.substr(at, size);
        at += size;
        return part;
    };
    const auto number = [&]() -> std::optional<std::uint64_t> {
        const std::optional<std::string_view> part = take(sizeof(std::uint64_t));
        if (!part)
            return std::nullopt;
        std::uint64_t value;
        std::memcpy(&value, part->data(), sizeof(value));
        return value;
    };
    while (at < data.size()) {
        const std::optional<std::uint64_t> nameSize = number();
        const std::optional<std::string_view> name = nameSize ? take(*nameSize) : std::nullopt;
        const std::optional<std::uint64_t> size = name ? number() : std::nullopt;
        const std::optional<std::string_view> bytes = size ? take(*size) : std::nullopt;
        if (!bytes)
            return std::nullopt;
        buttons.files.emplace(std::string(*name), std::string(*bytes));
    }
    if (buttons.files.empty())
        return std::nullopt;
    return buttons;
}

//! GTK 3 and GTK 4 cannot share a process, so a child loads GTK 4 and draws the buttons before SDL and the tray start; a child that hangs is killed.
std::optional<GtkWindowButtons> renderGtkWindowButtonsInChild() {
    int pipeEnds[2];
    if (pipe(pipeEnds) != 0)
        return std::nullopt;
    const pid_t child = fork();
    if (child < 0) {
        close(pipeEnds[0]);
        close(pipeEnds[1]);
        return std::nullopt;
    }
    if (child == 0) {
        close(pipeEnds[0]);
        const std::optional<GtkWindowButtons> buttons = renderGtkWindowButtons();
        const std::string data = buttons ? writeFiles(buttons->files) : std::string();
        const bool sent = writeAll(pipeEnds[1], data.data(), data.size());
        close(pipeEnds[1]);
        _exit(buttons && sent ? 0 : 1);
    }
    close(pipeEnds[1]);
    const std::optional<std::string> data = readUntilClosed(pipeEnds[0], 5000);
    close(pipeEnds[0]);
    if (!data)
        kill(child, SIGKILL);
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    if (!data || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return std::nullopt;
    return readFiles(*data);
}

//! The GNOME look comes from GTK itself, so the buttons follow the theme; KDE keeps the drawn buttons.
WindowButtonLayout readLinuxLayout() {
    WindowButtonLayout layout = readDesktopLayout();
    if (layout.style != "gnome")
        return layout;
    if (std::optional<GtkWindowButtons> buttons = gtkInProcess ? renderGtkWindowButtons() : renderGtkWindowButtonsInChild()) {
        layout.style = "gtk";
        layout.files = std::move(buttons->files);
    }
    return layout;
}

#endif

#if PLATFORM_WINDOWS

//! Windows has no call that draws caption buttons for a custom title bar; Windows Terminal and WinUI draw the glyphs of the system icon font, so this does too.
WindowButtonLayout readWindowsLayout() {
    WindowButtonLayout layout{"windows", {}, {"minimize", "maximize", "close"}};
    const char* windows = SDL_getenv("WINDIR");
    if (!windows || !*windows)
        return layout;
    for (const char* name : {"SegoeIcons.ttf", "segmdl2.ttf"})
        if (auto files = renderGlyphWindowButtons(std::filesystem::path(windows) / "Fonts" / name)) {
            layout.files = std::move(*files);
            break;
        }
    return layout;
}

#endif

}

void keepGtkOutOfProcess() {
    gtkInProcess = false;
    //! The layout is read now, before SDL starts its threads and before a tray loads GTK 3, which the child would inherit.
    getWindowButtonLayout();
}

const WindowButtonLayout& getWindowButtonLayout() {
#if PLATFORM_LINUX
    static const WindowButtonLayout layout = readLinuxLayout();
#elif defined(__APPLE__)
    static const WindowButtonLayout layout{"macos", {"close", "minimize", "maximize"}, {}};
#else
    static const WindowButtonLayout layout = readWindowsLayout();
#endif
    return layout;
}

}
