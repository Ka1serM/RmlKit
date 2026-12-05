#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Core/StdGaps.h"
#include "RmlKit/Rpc/Protocol.h"

namespace RmlKit::Rpc {

class Client final {
public:
    //! With an app id, the client saves the session of the user who logged in, and sends it again after each connect and at the next start.
    explicit Client(const std::string& url, std::string app = {});
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    template <const auto& M>
        requires MethodVariable<M>
    void call(const ArgumentsOf<M>& arguments, std::move_only_function<void(Result<ResponseOf<M>>)> done) {
        const std::uint32_t call = nextCall++;
        pending.emplace(call, [done = std::move(done)](Reply reply) mutable {
            if (!reply) {
                done(std::unexpected(std::move(reply.error())));
                return;
            }
            std::optional<ResponseOf<M>> response = decode<ResponseOf<M>>(*reply);
            if (!response) {
                done(Core::fail("bad-response", std::string("The app cannot read the response to ") + std::string(nameOf<M>) + "."));
                return;
            }
            done(std::move(*response));
        });
        send(encodeMessage({.kind = Kind::Request, .call = call, .id = methodId<M>}, arguments));
    }

    template <const auto& E>
        requires EventVariable<E>
    void on(std::move_only_function<void(const PayloadOf<E>&)> handler) {
        listeners[eventId<E>].push_back([handler = std::move(handler)](const std::span<const std::byte> payload) mutable {
            const std::optional<PayloadOf<E>> event = decode<PayloadOf<E>>(payload);
            if (!event)
                return false;
            handler(*event);
            return true;
        });
    }

    void onOpen(std::move_only_function<void()> listener) { openListeners.push_back(std::move(listener)); }
    //! Runs when the user logs in or out, also when the server refuses a saved session.
    void onSession(std::move_only_function<void()> listener) { sessionListeners.push_back(std::move(listener)); }

    bool isConnected() const { return connected; }
    //! The user that the server logged in, or an empty string; a saved session counts until the server answers it.
    const std::string& getUser() const { return session.user; }
    bool isLoggedIn() const { return !session.user.empty(); }

private:
    using Reply = std::expected<std::span<const std::byte>, Core::Error>;
    using Listener = std::move_only_function<bool(std::span<const std::byte>)>;

    class Socket;

    void send(std::vector<std::byte> bytes);
    void post(std::move_only_function<void(Client&)> action);
    void opened();
    void closed(const std::string& reason);
    void received(std::span<const std::byte> bytes);
    void sessionChanged(SessionInfo next);

    std::string app;
    SessionInfo session;
    std::shared_ptr<Client*> self = std::make_shared<Client*>(this);
    std::unique_ptr<Socket> socket;
    std::uint32_t nextCall = 1;
    std::unordered_map<std::uint32_t, std::move_only_function<void(Reply)>> pending;
    std::unordered_map<std::uint64_t, std::vector<Listener>> listeners;
    std::vector<std::vector<std::byte>> queued;
    std::vector<std::move_only_function<void()>> openListeners;
    std::vector<std::move_only_function<void()>> sessionListeners;
    bool connected = false;
};

}
