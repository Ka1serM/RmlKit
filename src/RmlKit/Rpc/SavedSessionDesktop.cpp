#include "RmlKit/Rpc/SavedSession.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

namespace RmlKit::Rpc {

namespace {
std::filesystem::path sessionPath(const std::string& app) {
    if (app.empty())
        return {};
    char* const folder = SDL_GetPrefPath("", app.c_str());
    if (!folder)
        return {};
    std::filesystem::path path = std::filesystem::path(reinterpret_cast<const char8_t*>(folder)) / "session";
    SDL_free(folder);
    return path;
}
}

SessionInfo loadSession(const std::string& app) {
    const std::filesystem::path path = sessionPath(app);
    if (path.empty())
        return {};
    std::ifstream file(path);
    SessionInfo session;
    if (!std::getline(file, session.token) || !std::getline(file, session.user))
        return {};
    return session;
}

void saveSession(const std::string& app, const SessionInfo& session) {
    const std::filesystem::path path = sessionPath(app);
    if (path.empty())
        return;
    std::error_code error;
    if (session.token.empty()) {
        std::filesystem::remove(path, error);
        return;
    }
    const std::string text = session.token + "\n" + session.user + "\n";
#if defined(_WIN32)
    std::ofstream file(path, std::ios::trunc);
    file << text;
    const bool written = static_cast<bool>(file);
#else
    //! Only the user can read the token.
    const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    const bool written = file >= 0 && write(file, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    if (file >= 0)
        close(file);
#endif
    if (!written)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The app cannot save its session, so the user logs in again at the next start.");
}

}
