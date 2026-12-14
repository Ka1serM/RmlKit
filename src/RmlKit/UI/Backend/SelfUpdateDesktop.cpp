#include "RmlKit/UI/Backend/SelfUpdate.h"

#include <array>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_process.h>

#include "RmlKit/Core/Utf8Path.h"
#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Backend/Download.h"

#if PLATFORM_WINDOWS
#include <windows.h>
#endif

namespace RmlKit::UI {

namespace {

using Installed = std::expected<void, Core::Error>;

#if PLATFORM_WINDOWS
constexpr std::string_view executableMagic = "MZ";
#else
constexpr std::string_view executableMagic = "\x7f"
                                             "ELF";
#endif

std::expected<std::filesystem::path, Core::Error> executablePath() {
#if PLATFORM_WINDOWS
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length == 0 || length == path.size())
        return Core::fail("update.path", std::format("Cannot find the executable: Windows error {}", GetLastError()));
    path.resize(length);
    return std::filesystem::path(path);
#else
    //! An AppImage runs from a mount that is read-only and goes away with the app; APPIMAGE names the file that the user started.
    if (const char* appImage = std::getenv("APPIMAGE"))
        return Core::pathFromUtf8(appImage);
    std::error_code error;
    std::filesystem::path path = std::filesystem::canonical("/proc/self/exe", error);
    if (error)
        return Core::fail("update.path", std::format("Cannot find the executable: {}", error.message()));
    return path;
#endif
}

std::filesystem::path withSuffix(const std::filesystem::path& path, const char* suffix) {
    std::filesystem::path result = path;
    result += suffix;
    return result;
}

Installed checkExecutable(const std::filesystem::path& file) {
    std::array<char, executableMagic.size()> head{};
    std::ifstream stream(file, std::ios::binary);
    stream.read(head.data(), head.size());
    if (!stream || std::string_view(head.data(), head.size()) != executableMagic)
        return Core::fail("update.file", "The download is not an executable for this system.");
    return {};
}

Installed replace(const std::filesystem::path& executable, const std::filesystem::path& staged) {
    std::error_code error;
#if PLATFORM_WINDOWS
    //! Windows locks the file of a running executable against writes, but lets it move inside its volume.
    const std::filesystem::path old = withSuffix(executable, ".old");
    std::filesystem::rename(executable, old, error);
    if (error)
        return Core::fail("update.replace", std::format("Cannot move {}: {}", Core::utf8(executable), error.message()));
    std::filesystem::rename(staged, executable, error);
    if (!error)
        return {};
    std::error_code restoreError;
    std::filesystem::rename(old, executable, restoreError);
    return Core::fail("update.replace", std::format("Cannot move the new version to {}: {}", Core::utf8(executable), error.message()));
#else
    using std::filesystem::perms;
    std::filesystem::permissions(staged, perms::owner_all | perms::group_read | perms::group_exec | perms::others_read | perms::others_exec, error);
    if (error)
        return Core::fail("update.replace", std::format("Cannot make {} executable: {}", Core::utf8(staged), error.message()));
    //! rename replaces the name at once, and the running process keeps the old file open until it exits.
    std::filesystem::rename(staged, executable, error);
    if (error)
        return Core::fail("update.replace", std::format("Cannot replace {}: {}", Core::utf8(executable), error.message()));
    return {};
#endif
}

Installed install(const Rml::String& url, const std::stop_token& stop) {
    const auto executable = executablePath();
    if (!executable)
        return std::unexpected(executable.error());
    const std::filesystem::path staged = withSuffix(*executable, ".new");
    std::error_code error;
    std::filesystem::remove(withSuffix(*executable, ".old"), error);
    if (error)
        return Core::fail("update.clean", std::format("Cannot remove the previous version: {}", error.message()));
    const auto downloaded = downloadToFile(url, staged, stop);
    Installed result = downloaded ? checkExecutable(staged) : Installed(std::unexpected(downloaded.error()));
    if (result)
        result = replace(*executable, staged);
    if (!result)
        std::filesystem::remove(staged, error);
    return result;
}

}

void installUpdate(const Rml::String& url, UpdateInstalled onInstalled) {
    Dispatcher::run([url, onInstalled = std::make_shared<UpdateInstalled>(std::move(onInstalled))](std::stop_token stop) {
        Installed result = install(url, stop);
        Dispatcher::postUi([onInstalled, result = std::move(result)]() mutable {
            (*onInstalled)(std::move(result));
        });
    });
}

std::expected<void, Core::Error> restartApp() {
    const auto executable = executablePath();
    if (!executable)
        return std::unexpected(executable.error());
    const std::string path = Core::utf8(*executable);
    const char* arguments[] = {path.c_str(), nullptr};
    //! SDL_DestroyProcess lets the process run on; it only frees the handle.
    SDL_Process* process = SDL_CreateProcess(arguments, false);
    if (!process)
        return Core::fail("update.restart", std::format("Cannot start {}: {}", path, SDL_GetError()));
    SDL_DestroyProcess(process);
    return {};
}

}
