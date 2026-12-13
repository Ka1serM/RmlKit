#include "RmlKit/UI/Models/Persisted.h"

#include <filesystem>
#include <format>
#include <fstream>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {

namespace {
std::filesystem::path persistedPath(const std::string_view key) {
    const char* const app = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING);
    if (!app)
        fatal("A persisted value needs the app id: construct it after the Application");
    char* const folder = SDL_GetPrefPath("", app);
    if (!folder)
        fatal(std::format("SDL_GetPrefPath failed: {}", SDL_GetError()));
    std::filesystem::path path = std::filesystem::path(reinterpret_cast<const char8_t*>(folder)) / "persisted";
    SDL_free(folder);
    return path / key;
}
}

std::optional<std::vector<std::byte>> loadPersisted(const std::string_view key) {
    std::ifstream file(persistedPath(key), std::ios::binary | std::ios::ate);
    if (!file)
        return std::nullopt;
    std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        bytes.clear();
    return bytes;
}

void savePersisted(const std::string_view key, const std::span<const std::byte> bytes) {
    const std::filesystem::path path = persistedPath(key);
    std::filesystem::path temporary = path;
    temporary += ".new";
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file.flush())
            error = std::make_error_code(std::errc::io_error);
    }
    //! A rename replaces the old file in one step, so a crash during the write keeps the old value.
    if (!error)
        std::filesystem::rename(temporary, path, error);
    if (error)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The app cannot save the setting %.*s: %s", static_cast<int>(key.size()), key.data(),
                    error.message().c_str());
}

void warnUnreadablePersisted(const std::string_view key) {
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The saved setting %.*s has an old or a damaged format, so the app uses the default.",
                static_cast<int>(key.size()), key.data());
}

}
