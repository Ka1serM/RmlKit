#pragma once

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "RmlKit/Rpc/Protocol.h"

namespace hv {
class WebSocketChannel;
}

namespace RmlKit::Rpc {

class Server;

//! The user and the role of a token. The role is the value of the app's role enum, and 0 for a login without a role.
struct TokenOwner {
    std::string user;
    std::int64_t role = 0;
};

//! Keeps the sessions that are logged in. The server calls it one call at a time, as it calls the handlers; give the server a store on a database, so the sessions outlive a restart.
class TokenStore {
public:
    virtual ~TokenStore() = default;
    //! The key is a hash of the token, never the token.
    virtual void save(std::string_view key, const TokenOwner& owner, std::chrono::system_clock::time_point expires) = 0;
    //! The user and role of the key, or nothing when the key is unknown or expired.
    virtual std::optional<TokenOwner> find(std::string_view key) = 0;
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
    //! Gives the app a new token for the user, which the app saves and sends again after each connect. The role is 0.
    void login(std::string user) { loginAs(std::move(user), 0); }
    //! Logs the user in with a role of the app's enum; the token store keeps the role with the token.
    template <typename Role>
        requires std::is_enum_v<Role>
    void login(std::string user, const Role role) {
        loginAs(std::move(user), static_cast<std::int64_t>(std::to_underlying(role)));
    }
    //! The user and the role together, so a check never sees one without the other.
    TokenOwner owner() const;
    //! The role of the user that logged in, as the app's enum.
    template <typename Role>
        requires std::is_enum_v<Role>
    Role role() const {
        return static_cast<Role>(owner().role);
    }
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
    void loginAs(std::string user, std::int64_t role);
    void resume(const std::string& token);
    //! Logs the connection out without the store, after the server erased the user's tokens.
    void forget();

    Server& server;
    std::weak_ptr<hv::WebSocketChannel> channel;
    mutable std::mutex mutex;
    std::string userId;
    std::int64_t roleValue = 0;
    std::string key;
};

//! A handler that takes it as its first parameter runs only for a user that logged in: [&](const LoggedIn& caller, ...). Others get the failure "unauthorized".
struct LoggedIn {
    std::string user;
    Session& session;
};

//! A handler that takes it as its first parameter runs only for a user that logged in with one of the roles: [&](const Authorized<Role::Admin>& caller, ...). Others get the failure "unauthorized".
template <auto First, decltype(First)... Others>
    requires std::is_enum_v<decltype(First)>
struct Authorized {
    using Role = decltype(First);

    static constexpr bool allows(const Role role) { return role == First || ((role == Others) || ...); }

    std::string user;
    Role role;
    Session& session;
};

template <typename>
inline constexpr bool isAuthorized = false;
template <auto First, decltype(First)... Others>
inline constexpr bool isAuthorized<Authorized<First, Others...>> = true;

//! The caller for a handler whose first parameter is Caller (LoggedIn or Authorized<...>), or the failure "unauthorized".
template <typename Caller>
    requires std::same_as<Caller, LoggedIn> || isAuthorized<Caller>
Result<Caller> authorize(Session& session) {
    const TokenOwner owner = session.owner();
    if (owner.user.empty())
        return Core::fail("unauthorized", "Log in first.");
    if constexpr (std::same_as<Caller, LoggedIn>)
        return LoggedIn{owner.user, session};
    else {
        const auto role = static_cast<typename Caller::Role>(owner.role);
        if (!Caller::allows(role))
            return Core::fail("unauthorized", "Your role cannot do this.");
        return Caller{owner.user, role, session};
    }
}

}
