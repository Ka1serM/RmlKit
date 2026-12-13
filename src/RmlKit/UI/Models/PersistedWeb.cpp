#include "RmlKit/UI/Models/Persisted.h"

#include <format>

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>

#include "RmlKit/UI/Backend/Fatal.h"

//! NOLINTBEGIN(readability-identifier-naming) The names are emscripten JS library imports from web/library.js.
extern "C" int rmlkit_read_storage(const char* key, char* buffer, int size);
extern "C" void rmlkit_write_storage(const char* key, const char* value);
//! NOLINTEND(readability-identifier-naming)

namespace RmlKit::UI {

namespace {
constexpr std::string_view hexDigits = "0123456789abcdef";

std::string storageKey(const std::string_view key) {
    const char* const app = SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING);
    if (!app)
        fatal("A persisted value needs the app id: construct it after the Application");
    return std::format("rmlkit.persisted.{}.{}", app, key);
}

int hexValue(const char digit) {
    const std::size_t index = hexDigits.find(digit);
    return index == std::string_view::npos ? -1 : static_cast<int>(index);
}
}

std::optional<std::vector<std::byte>> loadPersisted(const std::string_view key) {
    const std::string name = storageKey(key);
    const int size = rmlkit_read_storage(name.c_str(), nullptr, 0);
    if (size <= 0)
        return std::nullopt;
    //! The JS side writes a terminating zero after the text.
    std::string text(static_cast<std::size_t>(size), '\0');
    rmlkit_read_storage(name.c_str(), text.data(), size + 1);
    std::vector<std::byte> bytes;
    bytes.reserve(text.size() / 2);
    if (text.size() % 2)
        return bytes;
    for (std::size_t index = 0; index < text.size(); index += 2) {
        const int high = hexValue(text[index]);
        const int low = hexValue(text[index + 1]);
        if (high < 0 || low < 0)
            return std::vector<std::byte>{};
        bytes.push_back(static_cast<std::byte>(high * 16 + low));
    }
    return bytes;
}

void savePersisted(const std::string_view key, const std::span<const std::byte> bytes) {
    std::string text;
    text.reserve(bytes.size() * 2);
    for (const std::byte byte : bytes) {
        text.push_back(hexDigits[std::to_integer<std::size_t>(byte) >> 4]);
        text.push_back(hexDigits[std::to_integer<std::size_t>(byte) & 15]);
    }
    rmlkit_write_storage(storageKey(key).c_str(), text.c_str());
}

void warnUnreadablePersisted(const std::string_view key) {
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The saved setting %.*s has an old or a damaged format, so the app uses the default.",
                static_cast<int>(key.size()), key.data());
}

}
