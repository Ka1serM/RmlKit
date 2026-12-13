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

//! Keeps the logged-in sessions; the server calls it one call at a time. A store on a database keeps the sessions after a restart.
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
    Session(Server& server, std::weak_ptr<hv::WebSocketChannel> channel, std::string address = {})
        : server(server), channel(std::move(channel)), clientAddress(std::move(address)) {}

    //! The address of the app: the ServerOptions::addressHeader of its request, or the address of the peer when the request has no such header.
    const std::string& address() const { return clientAddress; }

    //! The user that logged in on this connection, or an empty string.
    std::string user() const;
    bool loggedIn() const { return !user().empty(); }
    //! Gives the app a new token for the user, which the app saves and sends again after each connect. The role is 0.
    void login(std::string user) { loginAs(std::move(user), 0, std::nullopt); }
    //! Logs the user in with a role of the app's enum; the token store keeps the role with the token.
    template <typename Role>
        requires std::is_enum_v<Role>
    void login(std::string user, const Role role) {
        loginAs(std::move(user), static_cast<std::int64_t>(std::to_underlying(role)), std::nullopt);
    }
    //! As login with a role, and keeps an id such as a device for this connection only: a resumed session has no subject.
    template <typename Role>
        requires std::is_enum_v<Role>
    void login(std::string user, const Role role, const std::int64_t subject) {
        loginAs(std::move(user), static_cast<std::int64_t>(std::to_underlying(role)), subject);
    }
    //! The user and the role together, so a check never sees one without the other.
    TokenOwner owner() const;
    //! The subject of the login on this connection, or nothing.
    std::optional<std::int64_t> subject() const;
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
    void loginAs(std::string user, std::int64_t role, std::optional<std::int64_t> subject);
    void resume(const std::string& token);
    //! Logs the connection out without the store, after the server erased the user's tokens.
    void forget();

    Server& server;
    std::weak_ptr<hv::WebSocketChannel> channel;
    const std::string clientAddress;
    mutable std::mutex mutex;
    std::string userId;
    std::int64_t roleValue = 0;
    std::optional<std::int64_t> subjectValue;
    std::string key;
};

//! A handler that takes it as its first parameter runs only for a user that logged in: [&](const LoggedIn& caller, ...). Others get the failure "unauthorized".
struct LoggedIn {
    std::string user;
    Session& session;
};

//! A handler with it as first parameter runs only for one of the roles: [&](const Authorized<Role::Admin>& caller, ...). Others get "unauthorized".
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
