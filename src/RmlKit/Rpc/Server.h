#pragma once

#include <chrono>
#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Core/StdGaps.h"
#include "RmlKit/Rpc/Http.h"
#include "RmlKit/Rpc/Protocol.h"
#include "RmlKit/Rpc/Session.h"

namespace hv {
class EventLoop;
struct HttpService;
class WebSocketChannel;
class WebSocketServer;
struct WebSocketService;
}

namespace RmlKit::Rpc {

struct ServerOptions {
    std::string host = "127.0.0.1";
    int port = 9080;
    //! A browser page connects only from these origins, for example "http://127.0.0.1:8080". An app that is not a browser connects from any origin.
    std::vector<std::string> origins;
    //! The server serves the files of this folder over HTTP for every path that is not a download, a ".br" file when the browser accepts it. Empty: no files.
    std::filesystem::path webFolder;
    //! Each thread runs an event loop for its connections; 0 starts one thread for each core.
    int threads = 0;
    //! The threads of the worker handlers, which run next to the other handlers.
    int workers = 4;
    std::uint32_t maxConnections = 100000;
    std::size_t maxMessageSize = 1024 * 1024;
    //! The server closes a connection when this many bytes of replies and events wait for it; make it larger than the largest reply.
    std::size_t maxQueuedBytes = 16 * 1024 * 1024;
    //! The sessions that are logged in; without a store, the server keeps them in memory until it stops.
    std::shared_ptr<TokenStore> sessions;
    std::chrono::seconds sessionLifetime = std::chrono::days(30);
    //! The header in which a proxy in front of the server gives the address of the app, for example "CF-Connecting-IP".
    std::string addressHeader;
};

//! The event loops read and write in parallel, but the handlers run one at a time, as in Node.js.
class Server final {
public:
    explicit Server(ServerOptions options = {});
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    //! The handler returns the response or a failure. A first parameter Session&, const LoggedIn& or const Authorized<Role::Admin>& guards it.
    template <const auto& M, typename Handler>
        requires MethodVariable<M>
    void on(Handler handler) {
        addMethod(methodId<M>, nameOf<M>, makeCall<M>(std::move(handler)), false);
    }

    //! As on, but the handler runs on a worker thread, at the same time as other handlers: for slow work such as hashing a password. It locks what it shares.
    template <const auto& M, typename Handler>
        requires MethodVariable<M>
    void onWorker(Handler handler) {
        addMethod(methodId<M>, nameOf<M>, makeCall<M>(std::move(handler)), true);
    }

    //! Sends the event to every app. Any thread can broadcast.
    template <const auto& E>
        requires EventVariable<E>
    void broadcast(const PayloadOf<E>& payload) {
        sendWhere(encodeMessage({.kind = Kind::Event, .id = eventId<E>}, payload), {});
    }

    //! Sends the event to each connection where the user logged in.
    template <const auto& E>
        requires EventVariable<E>
    void sendTo(const std::string& user, const PayloadOf<E>& payload) {
        sendWhere(encodeMessage({.kind = Kind::Event, .id = eventId<E>}, payload), [user](const Session& session) {
            return session.user() == user;
        });
    }

    //! Sends the event to each connection where the filter accepts the session.
    template <const auto& E>
        requires EventVariable<E>
    void sendIf(std::function<bool(const Session&)> filter, const PayloadOf<E>& payload) {
        sendWhere(encodeMessage({.kind = Kind::Event, .id = eventId<E>}, payload), std::move(filter));
    }

    //! Runs the action at each interval while the server runs, one at a time with the handlers, so it may use what the handlers use.
    void every(std::chrono::milliseconds interval, std::function<void()> action);

    //! Runs the action after a connection closes, one at a time with the handlers, with the session of that connection.
    void onClose(std::function<void(const Session&)> action);

    //! Any thread can post an action, which a worker thread runs soon, one at a time with the handlers, so it may use what the handlers use.
    void post(std::move_only_function<void()> action);

    //! Logs the user out on every connection and erases the user's tokens, for example after a new password.
    void logout(const std::string& user);

    //! Serves "GET <prefix><rest>" with the file that the handler gives for rest, with Range support. The handler runs one at a time with the other handlers.
    void onDownload(std::string prefix, DownloadHandler handler);

    //! Serves until stop(), and returns the exit code of the program: 1 when the server cannot listen.
    int run();
    //! Any thread, also a handler, can stop the server.
    void stop();

private:
    friend class Session;

    using Call = std::move_only_function<std::vector<std::byte>(Session&, std::uint32_t, std::span<const std::byte>)>;
    using Channel = std::shared_ptr<hv::WebSocketChannel>;
    using Filter = std::function<bool(const Session&)>;
    struct Route {
        Call call;
        bool worker = false;
    };
    //! Only the thread of the loop changes its channels, so a broadcast runs on every loop at the same time without a lock.
    struct Group {
        hv::EventLoop* loop = nullptr;
        std::unordered_set<Channel> channels;
    };

    template <typename>
    struct FirstParameter {
        using Type = void;
    };
    template <typename Class, typename Returned, typename First, typename... Rest>
    struct FirstParameter<Returned (Class::*)(First, Rest...) const> {
        using Type = std::remove_cvref_t<First>;
    };
    template <typename Class, typename Returned, typename First, typename... Rest>
    struct FirstParameter<Returned (Class::*)(First, Rest...)> {
        using Type = std::remove_cvref_t<First>;
    };
    template <typename Class, typename Returned, typename First, typename... Rest>
    struct FirstParameter<Returned (Class::*)(First, Rest...) const noexcept> {
        using Type = std::remove_cvref_t<First>;
    };
    template <typename Class, typename Returned, typename First, typename... Rest>
    struct FirstParameter<Returned (Class::*)(First, Rest...) noexcept> {
        using Type = std::remove_cvref_t<First>;
    };
    //! The Authorized<...> type that a handler takes first, or void.
    template <typename Handler>
    static auto callerOf() {
        if constexpr (requires { &Handler::operator(); })
            return std::type_identity<typename FirstParameter<decltype(&Handler::operator())>::Type>{};
        else
            return std::type_identity<void>{};
    }
    template <typename Handler>
    using CallerOf = typename decltype(callerOf<Handler>())::type;

    template <const auto& M, typename Handler, typename... Values>
    static Result<ResponseOf<M>> invoke(Handler& handler, Session& session, Values&... values) {
        if constexpr (std::invocable<Handler&, Session&, Values&&...>)
            return respond<M>(handler, session, std::move(values)...);
        else if constexpr (isAuthorized<CallerOf<Handler>>) {
            const auto caller = authorize<CallerOf<Handler>>(session);
            if (!caller)
                return std::unexpected(caller.error());
            return respond<M>(handler, *caller, std::move(values)...);
        } else if constexpr (std::invocable<Handler&, const LoggedIn&, Values&&...>) {
            const auto caller = authorize<LoggedIn>(session);
            if (!caller)
                return std::unexpected(caller.error());
            return respond<M>(handler, *caller, std::move(values)...);
        } else {
            static_assert(std::invocable<Handler&, Values&&...>,
                          "The handler takes the arguments of the method, after a Session&, a const LoggedIn& or a const Authorized<...>& if it needs one");
            return respond<M>(handler, std::move(values)...);
        }
    }

    //! A handler of a void method returns nothing, or a Result<void> with a failure.
    template <const auto& M, typename Handler, typename... Values>
    static Result<ResponseOf<M>> respond(Handler& handler, Values&&... values) {
        using Returned = std::invoke_result_t<Handler&, Values&&...>;
        if constexpr (std::is_void_v<Returned>) {
            handler(std::forward<Values>(values)...);
            return Done{};
        } else if constexpr (std::same_as<Returned, Result<void>>) {
            const Result<void> result = handler(std::forward<Values>(values)...);
            if (!result)
                return std::unexpected(result.error());
            return Done{};
        } else
            return handler(std::forward<Values>(values)...);
    }

    template <const auto& M, typename Handler>
    static Call makeCall(Handler handler) {
        return [handler = std::move(handler)](Session& session, const std::uint32_t call, const std::span<const std::byte> payload) mutable {
            std::optional<ArgumentsOf<M>> arguments = decode<ArgumentsOf<M>>(payload);
            if (!arguments)
                return encodeFailure(call, {"bad-request", std::format("The server cannot read the arguments of {}.", nameOf<M>)});
            const Result<ResponseOf<M>> result = std::apply(
                [&](auto&... values) {
                    return invoke<M>(handler, session, values...);
                },
                *arguments);
            if (!result)
                return encodeFailure(call, result.error());
            return encodeMessage({.kind = Kind::Response, .call = call}, *result);
        };
    }

    void addMethod(std::uint64_t id, std::string_view name, Call call, bool worker);
    bool allows(const std::string& origin) const;
    void receive(const Channel& channel, const std::string& message);
    void sendWhere(std::vector<std::byte> bytes, Filter filter);
    //! Runs the action on each session, on the thread of its loop.
    void forEachSession(std::function<void(Session&)> action);
    void startWorkers();
    void stopWorkers();
    void postWork(std::move_only_function<void()> work);
    Group& currentGroup();

    ServerOptions options;
    struct Timer {
        std::chrono::milliseconds interval;
        std::function<void()> action;
        std::chrono::steady_clock::time_point due;
    };

    void runTimers();

    std::unordered_map<std::uint64_t, Route> methods;
    std::vector<Timer> timers;
    std::function<void(const Session&)> closed;
    //! Session::login calls the token store from inside a handler, which already holds the lock.
    std::recursive_mutex handlerMutex;
    std::mutex groupMutex;
    std::unordered_map<hv::EventLoop*, std::unique_ptr<Group>> groups;
    std::mutex stopMutex;
    std::condition_variable stopped;
    bool stopping = false;
    std::mutex workMutex;
    std::condition_variable workReady;
    std::deque<std::move_only_function<void()>> work;
    std::vector<std::thread> workerThreads;
    bool workersStopping = false;
    std::unique_ptr<hv::HttpService> handshake;
    std::unique_ptr<hv::WebSocketService> service;
    std::unique_ptr<hv::WebSocketServer> socket;
    std::unique_ptr<HttpRoutes> http;
};

}
