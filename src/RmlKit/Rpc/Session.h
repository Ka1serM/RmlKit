#pragma once

#include <chrono>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "RmlKit/Rpc/Protocol.h"

namespace hv {
class WebSocketChannel;
}

namespace RmlKit::Rpc {

class Server;

//! Keeps the sessions that are logged in. The server calls it one call at a time, as it calls the handlers; give the server a store on a database, so the sessions outlive a restart.
class TokenStore {
public:
    virtual ~TokenStore() = default;
    //! The key is a hash of the token, never the token.
    virtual void save(std::string_view key, std::string_view user, std::chrono::system_clock::time_point expires) = 0;
    //! The user of the key, or nothing when the key is unknown or expired.
    virtual std::optional<std::string> find(std::string_view key) = 0;
    virtual void erase(std::string_view key) = 0;
    virtual void eraseUser(std::string_view user) = 0;
};

//! One connection of an app. A handler takes it as its first parameter: [&](Session& session, ...).
class Session final {
public:
    Session(Server& server, std::weak_ptr<hv::WebSocketChannel> channel) : server(server), channel(std::move(channel)) {}

    //! The user that logged in on this connection, or an empty string.
    std::string user() const;
    bool loggedIn() const { return !user().empty(); }
    //! Gives the app a new token for the user, which the app saves and sends again after each connect.
    void login(std::string user);
    //! Forgets the token here and in the app.
    void logout();

    template <const auto& E>
        requires EventVariable<E>
    void send(const PayloadOf<E>& payload) {
        sendBytes(encodeMessage({.kind = Kind::Event, .id = eventId<E>}, payload));
    }

private:
    friend class Server;

    void sendBytes(const std::vector<std::byte>& bytes);
    void sendSession(const SessionInfo& info);
    void resume(const std::string& token);
    //! Logs the connection out without the store, after the server erased the user's tokens.
    void forget();

    Server& server;
    std::weak_ptr<hv::WebSocketChannel> channel;
    mutable std::mutex mutex;
    std::string userId;
    std::string key;
};

//! A handler that takes it as its first parameter runs only for a user that logged in: [&](const LoggedIn& caller, ...). Others get the failure "unauthorized".
struct LoggedIn {
    std::string user;
    Session& session;
};

}
