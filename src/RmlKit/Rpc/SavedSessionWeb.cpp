#include "RmlKit/Rpc/SavedSession.h"

#include <string>

//! NOLINTBEGIN(readability-identifier-naming) The names are emscripten JS library imports from web/library.js.
extern "C" int rmlkit_read_storage(const char* key, char* buffer, int size);
extern "C" void rmlkit_write_storage(const char* key, const char* value);
//! NOLINTEND(readability-identifier-naming)

namespace RmlKit::Rpc {

namespace {
std::string storageKey(const std::string& app) {
    return "rmlkit.session." + app;
}
}

SessionInfo loadSession(const std::string& app) {
    if (app.empty())
        return {};
    const std::string key = storageKey(app);
    const int size = rmlkit_read_storage(key.c_str(), nullptr, 0);
    if (size <= 0)
        return {};
    //! The JS side writes a terminating zero after the text.
    std::string text(static_cast<std::size_t>(size), '\0');
    rmlkit_read_storage(key.c_str(), text.data(), size + 1);
    const std::size_t split = text.find('\n');
    if (split == std::string::npos)
        return {};
    return {text.substr(0, split), text.substr(split + 1)};
}

void saveSession(const std::string& app, const SessionInfo& session) {
    if (app.empty())
        return;
    rmlkit_write_storage(storageKey(app).c_str(), session.token.empty() ? "" : (session.token + "\n" + session.user).c_str());
}

}
