#include "RmlKit/Rpc/Client.h"

#include <optional>
#include <utility>

#include <SDL3/SDL_log.h>

#include "RmlKit/Rpc/ClientSocket.h"
#include "RmlKit/Rpc/SavedSession.h"
#include "RmlKit/UI/Backend/Dispatcher.h"

namespace RmlKit::Rpc {

Client::Client(const std::string& url, std::string app)
    : app(std::move(app)), session(loadSession(this->app)), socket(std::make_unique<Socket>(*this, url)) {}

Client::~Client() = default;

void Client::send(std::vector<std::byte> bytes) {
    if (!connected) {
        queued.push_back(std::move(bytes));
        return;
    }
    socket->send(bytes);
}

void Client::post(std::move_only_function<void(Client&)> action) {
    UI::Dispatcher::postUi([client = std::weak_ptr(self), action = std::move(action)]() mutable {
        if (const std::shared_ptr<Client*> alive = client.lock())
            action(**alive);
    });
}

void Client::opened() {
    connected = true;
    //! The server reads the messages of a connection in order, so the requests that wait run with the session.
    if (!session.token.empty())
        socket->send(encodeMessage({.kind = Kind::Resume}, session.token));
    for (const std::vector<std::byte>& bytes : queued)
        socket->send(bytes);
    queued.clear();
    for (std::move_only_function<void()>& listener : openListeners)
        listener();
}

void Client::closed(const std::string& reason) {
    connected = false;
    queued.clear();
    auto failed = std::exchange(pending, {});
    for (auto& [call, done] : failed)
        done(Core::fail("disconnected", reason.empty() ? "The connection to the server closed." : reason));
}

void Client::received(const std::span<const std::byte> bytes) {
    const std::expected<Message, Core::Error> message = decodeMessage(bytes);
    if (!message) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The server sent a message that the app cannot read: %s", message.error().message.c_str());
        return;
    }
    const Header& header = message->header;
    if (header.kind == Kind::Event) {
        const auto found = listeners.find(header.id);
        if (found == listeners.end())
            return;
        for (Listener& listener : found->second)
            if (!listener(message->payload))
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The app cannot read an event from the server.");
        return;
    }
    if (header.kind == Kind::Session) {
        std::optional<SessionInfo> next = decode<SessionInfo>(message->payload);
        if (!next) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The app cannot read the session that the server sent.");
            return;
        }
        sessionChanged(std::move(*next));
        return;
    }
    if (header.kind == Kind::Request || header.kind == Kind::Resume) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The server sent a request, and only a client sends requests.");
        return;
    }
    const auto found = pending.find(header.call);
    if (found == pending.end()) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The server answered the unknown call %u.", header.call);
        return;
    }
    std::move_only_function<void(Reply)> done = std::move(found->second);
    pending.erase(found);
    if (header.kind == Kind::Failure)
        done(std::unexpected(decodeFailure(message->payload)));
    else
        done(message->payload);
}

void Client::sessionChanged(SessionInfo next) {
    const bool userChanged = next.user != session.user;
    if (next.token != session.token)
        saveSession(app, next);
    session = std::move(next);
    if (!userChanged)
        return;
    for (std::move_only_function<void()>& listener : sessionListeners)
        listener();
}

}
