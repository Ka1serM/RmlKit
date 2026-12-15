#include "RmlKit/UI/Backend/Autostart.h"

#include <format>

#include "RmlKit/Core/Utf8Path.h"

#if PLATFORM_WINDOWS

#include <string>

#include <windows.h>

namespace RmlKit::UI {

namespace {

constexpr const wchar_t* runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

std::wstring wide(const Rml::String& text) {
    return Core::pathFromUtf8(text.c_str()).wstring();
}

std::unexpected<Core::Error> failure(const char* action, const LSTATUS status) {
    return Core::fail("autostart", std::format("Cannot {} the Run value: Windows error {}", action, status));
}

}

std::expected<bool, Core::Error> isAutostartOn(const Rml::String& id) {
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, runKey, wide(id).c_str(), RRF_RT_REG_SZ, nullptr, nullptr, nullptr);
    if (status == ERROR_FILE_NOT_FOUND)
        return false;
    if (status != ERROR_SUCCESS)
        return failure("read", status);
    return true;
}

std::expected<void, Core::Error> setAutostart(const Rml::String& id, const bool on) {
    if (!on) {
        const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, wide(id).c_str());
        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND)
            return failure("delete", status);
        return {};
    }
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (length == 0 || length == executable.size())
        return Core::fail("autostart", std::format("Cannot find the executable: Windows error {}", GetLastError()));
    executable.resize(length);
    const std::wstring command = L"\"" + executable + L"\" " + Core::pathFromUtf8(Rml::String(backgroundArgument).c_str()).wstring();
    const LSTATUS status =
        RegSetKeyValueW(HKEY_CURRENT_USER, runKey, wide(id).c_str(), REG_SZ, command.c_str(), static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    if (status != ERROR_SUCCESS)
        return failure("write", status);
    return {};
}

}

#else

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace RmlKit::UI {

namespace {

std::expected<std::filesystem::path, Core::Error> launcherPath(const Rml::String& id) {
    if (const char* base = std::getenv("XDG_CONFIG_HOME"); base && *base)
        return Core::pathFromUtf8(base) / "autostart" / (id + ".desktop");
    const char* home = std::getenv("HOME");
    if (!home || !*home)
        return Core::fail("autostart", "Neither XDG_CONFIG_HOME nor HOME is set, so the config folder is unknown.");
    return Core::pathFromUtf8(home) / ".config" / "autostart" / (id + ".desktop");
}

//! The Exec key of the desktop entry spec quotes an argument and escapes these four characters in it.
std::string execArgument(const std::string& path) {
    std::string argument = "\"";
    for (const char c : path) {
        if (c == '\\' || c == '"' || c == '$' || c == '`')
            argument += '\\';
        argument += c;
    }
    return argument + '"';
}

}

std::expected<bool, Core::Error> isAutostartOn(const Rml::String& id) {
    const auto launcher = launcherPath(id);
    if (!launcher)
        return std::unexpected(launcher.error());
    std::error_code error;
    const bool exists = std::filesystem::exists(*launcher, error);
    if (error)
        return Core::fail("autostart", std::format("Cannot read '{}': {}", Core::utf8(*launcher), error.message()));
    return exists;
}

std::expected<void, Core::Error> setAutostart(const Rml::String& id, const bool on) {
    const auto launcher = launcherPath(id);
    if (!launcher)
        return std::unexpected(launcher.error());
    std::error_code error;
    if (!on) {
        std::filesystem::remove(*launcher, error);
        if (error)
            return Core::fail("autostart", std::format("Cannot remove '{}': {}", Core::utf8(*launcher), error.message()));
        return {};
    }
    const std::filesystem::path executable = std::filesystem::canonical("/proc/self/exe", error);
    if (error)
        return Core::fail("autostart", std::format("Cannot find the executable: {}", error.message()));
    std::filesystem::create_directories(launcher->parent_path(), error);
    if (error)
        return Core::fail("autostart", std::format("Cannot create '{}': {}", Core::utf8(launcher->parent_path()), error.message()));
    std::ofstream stream(*launcher, std::ios::binary | std::ios::trunc);
    stream << std::format("[Desktop Entry]\nType=Application\nName={}\nExec={} {}\nTerminal=false\nX-GNOME-Autostart-enabled=true\n", PRODUCT_NAME,
                          execArgument(Core::utf8(executable)), backgroundArgument);
    stream.close();
    if (!stream)
        return Core::fail("autostart", std::format("Cannot write '{}'.", Core::utf8(*launcher)));
    return {};
}

}

#endif

namespace RmlKit::UI {

namespace {

bool background = false;

}

bool startedInBackground() {
    return background;
}

void readStartArguments(const int argc, char** argv) {
    for (int index = 1; index < argc; ++index)
        if (argv[index] == backgroundArgument)
            background = true;
}

}
