#include "RmlKit/Rpc/Server.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>

#include <hv/EventLoop.h>
#include <hv/HttpService.h>
#include <hv/WebSocketServer.h>
#include <hv/hlog.h>

#include "RmlKit/Rpc/Password.h"

#if defined(__linux__)
#include <sys/resource.h>
#endif

namespace RmlKit::Rpc {

namespace {
constexpr int pingInterval = 25000;
constexpr int handshakeTimeout = 10000;
//! The count also holds frame headers, pongs and the start of the next message.
constexpr std::size_t frameAllowance = 64 * 1024;

struct Inbox {
    hread_cb read = nullptr;
    std::size_t received = 0;
    std::size_t limit = 0;
};

//! libhv keeps the whole message before it calls onmessage, so the server counts the bytes of each connection as they arrive.
thread_local std::unordered_map<hio_t*, Inbox> inboxes;

void countRead(hio_t* io, void* data, const int size) {
    const auto inbox = inboxes.find(io);
    if (inbox == inboxes.end()) {
        hio_close(io);
        return;
    }
    inbox->second.received += static_cast<std::size_t>(size);
    if (inbox->second.received > inbox->second.limit) {
        hio_close(io);
        return;
    }
    const hread_cb read = inbox->second.read;
    read(io, data, size);
}

std::span<const std::byte> asBytes(const std::string& text) {
    return std::as_bytes(std::span(text.data(), text.size()));
}

void sendBytesTo(hv::WebSocketChannel& channel, const std::vector<std::byte>& bytes) {
    channel.send(reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), WS_OPCODE_BINARY);
}

void refuse(hv::WebSocketChannel& channel, const std::uint16_t code, const std::string_view reason) {
    std::string payload{static_cast<char>(code >> 8), static_cast<char>(code & 0xFF)};
    payload += reason;
    channel.send(payload, WS_OPCODE_CLOSE);
    channel.close();
}

bool isWebSocketHandshake(HttpRequest& request) {
    if (request.method != HTTP_GET || !request.IsUpgrade() || stricmp(request.GetHeader("Upgrade").c_str(), "websocket") != 0)
        return false;
    const std::string length = request.GetHeader("Content-Length");
    return (length.empty() || length == "0") && request.GetHeader("Transfer-Encoding").empty();
}

//! Keeps the sessions until the server stops.
class MemoryTokenStore final : public TokenStore {
public:
    void save(const std::string_view key, const TokenOwner& owner, const std::chrono::system_clock::time_point expires) override {
        const auto now = std::chrono::system_clock::now();
        std::erase_if(entries, [now](const auto& entry) {
            return entry.second.expires <= now;
        });
        entries[std::string(key)] = {owner, expires};
    }

    std::optional<TokenOwner> find(const std::string_view key) override {
        const auto found = entries.find(std::string(key));
        if (found == entries.end() || found->second.expires <= std::chrono::system_clock::now())
            return std::nullopt;
        return found->second.owner;
    }

    void erase(const std::string_view key) override { entries.erase(std::string(key)); }

    void eraseUser(const std::string_view user) override {
        std::erase_if(entries, [user](const auto& entry) {
            return entry.second.owner.user == user;
        });
    }

private:
    struct Entry {
        TokenOwner owner;
        std::chrono::system_clock::time_point expires;
    };
    std::unordered_map<std::string, Entry> entries;
};

std::shared_ptr<Session> sessionOf(hv::WebSocketChannel& channel) {
    return channel.getContextPtr<Session>();
}

//! Each connection needs a file descriptor, and the soft limit on Linux is often 1024. Windows has no such limit for sockets.
void raiseOpenFileLimit() {
#if defined(__linux__)
    rlimit limit{};
    if (getrlimit(RLIMIT_NOFILE, &limit) != 0 || limit.rlim_cur >= limit.rlim_max)
        return;
    limit.rlim_cur = limit.rlim_max;
    setrlimit(RLIMIT_NOFILE, &limit);
#endif
}
}

Server::Server(ServerOptions options)
    : options(std::move(options)), handshake(std::make_unique<hv::HttpService>()), service(std::make_unique<hv::WebSocketService>()),
      socket(std::make_unique<hv::WebSocketServer>(service.get())), http(std::make_unique<HttpRoutes>(this->options.webFolder, handlerMutex)) {
    if (!this->options.sessions)
        this->options.sessions = std::make_shared<MemoryTokenStore>();
    //! The default HTTP service serves the files in /var/www/html and writes an access log.
    handshake->document_root.clear();
    handshake->home_page.clear();
    handshake->enable_access_log = 0;
    handshake->keepalive_timeout = handshakeTimeout;
    handshake->headerHandler = http_sync_handler([this](HttpRequest* request, HttpResponse*) {
        if (!request->IsUpgrade())
            return http->admit(*request);
        if (!isWebSocketHandshake(*request))
            return static_cast<int>(HTTP_STATUS_BAD_REQUEST);
        const std::string origin = request->GetHeader("Origin");
        if (allows(origin))
            return static_cast<int>(HTTP_STATUS_OK);
        std::fprintf(stderr, "The server refuses a page from %s. Add the origin to ServerOptions::origins.\n", origin.c_str());
        return static_cast<int>(HTTP_STATUS_FORBIDDEN);
    });
    handshake->processor = [this](const HttpContextPtr& context) {
        return http->handle(context);
    };
    socket->registerHttpService(handshake.get());
    service->setPingInterval(pingInterval);
    service->onopen = [this](const Channel& channel, const HttpRequestPtr& request) {
        hio_t* const io = channel->io();
        //! Without TCP_NODELAY, an event waits up to 40 ms for the ACK of the previous one, because a client does not answer events.
        tcp_nodelay(channel->fd(), 1);
        hio_set_max_write_bufsize(io, static_cast<std::uint32_t>(std::min<std::size_t>(this->options.maxQueuedBytes, UINT32_MAX)));
        inboxes[io] = {.read = hio_getcb_read(io), .received = 0, .limit = this->options.maxMessageSize + frameAllowance};
        hio_setcb_read(io, countRead);
        std::string address = this->options.addressHeader.empty() ? std::string() : request->GetHeader(this->options.addressHeader.c_str());
        if (address.empty())
            address = request->client_addr.ip;
        channel->setContextPtr(std::make_shared<Session>(*this, channel, std::move(address)));
        currentGroup().channels.insert(channel);
    };
    service->onclose = [this](const Channel& channel) {
        inboxes.erase(channel->io());
        currentGroup().channels.erase(channel);
        if (const std::shared_ptr<Session> session = sessionOf(*channel); session && closed)
            post([this, session] {
                closed(*session);
            });
    };
    service->onmessage = [this](const Channel& channel, const std::string& message) {
        if (const auto inbox = inboxes.find(channel->io()); inbox != inboxes.end())
            inbox->second.received = 0;
        receive(channel, message);
    };
}

Server::~Server() = default;

int Server::run() {
    raiseOpenFileLimit();
    hlog_disable();
    const int threads = options.threads > 0 ? options.threads : static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    socket->setHost(options.host.c_str());
    socket->setPort(options.port);
    socket->setThreadNum(threads);
    socket->setMaxWorkerConnectionNum(std::max<std::uint32_t>(1, options.maxConnections / static_cast<std::uint32_t>(threads)));
    if (socket->start() != 0) {
        std::fprintf(stderr, "The server cannot listen on %s:%d.\n", options.host.c_str(), options.port);
        return 1;
    }
    startWorkers();
    std::jthread timerThread([this] {
        runTimers();
    });
    std::printf("The server listens on ws://%s:%d with %d threads\n", options.host.c_str(), options.port, threads);
    std::fflush(stdout);
    std::unique_lock lock(stopMutex);
    stopped.wait(lock, [this] {
        return stopping;
    });
    lock.unlock();
    socket->stop();
    stopWorkers();
    return 0;
}

void Server::every(const std::chrono::milliseconds interval, std::function<void()> action) {
    timers.push_back({.interval = interval, .action = std::move(action), .due = std::chrono::steady_clock::now() + interval});
}

void Server::runTimers() {
    if (timers.empty())
        return;
    std::unique_lock lock(stopMutex);
    while (true) {
        const auto next = std::ranges::min_element(timers, {}, &Timer::due);
        if (stopped.wait_until(lock, next->due, [this] {
                return stopping;
            }))
            return;
        lock.unlock();
        {
            const std::scoped_lock handlers(handlerMutex);
            next->action();
        }
        next->due += next->interval;
        lock.lock();
    }
}

void Server::onClose(std::function<void(const Session&)> action) {
    closed = std::move(action);
}

void Server::post(std::move_only_function<void()> action) {
    postWork([this, action = std::move(action)] mutable {
        const std::scoped_lock lock(handlerMutex);
        action();
    });
}

void Server::onDownload(std::string prefix, DownloadHandler handler) {
    http->addDownload(std::move(prefix), std::move(handler));
}

void Server::stop() {
    {
        const std::scoped_lock lock(stopMutex);
        stopping = true;
    }
    stopped.notify_all();
}

void Server::logout(const std::string& user) {
    {
        const std::scoped_lock lock(handlerMutex);
        options.sessions->eraseUser(user);
    }
    forEachSession([user](Session& session) {
        if (session.user() == user)
            session.forget();
    });
}

void Server::startWorkers() {
    workersStopping = false;
    for (int index = 0; index < std::max(1, options.workers); ++index)
        workerThreads.emplace_back([this] {
            while (true) {
                std::unique_lock lock(workMutex);
                workReady.wait(lock, [this] {
                    return workersStopping || !work.empty();
                });
                if (work.empty())
                    return;
                std::move_only_function<void()> next = std::move(work.front());
                work.pop_front();
                lock.unlock();
                next();
            }
        });
}

//! The workers finish the work that waits, so each call gets its answer.
void Server::stopWorkers() {
    {
        const std::scoped_lock lock(workMutex);
        workersStopping = true;
    }
    workReady.notify_all();
    for (std::thread& thread : workerThreads)
        thread.join();
    workerThreads.clear();
}

void Server::postWork(std::move_only_function<void()> next) {
    {
        const std::scoped_lock lock(workMutex);
        work.push_back(std::move(next));
    }
    workReady.notify_one();
}

void Server::addMethod(const std::uint64_t id, const std::string_view name, Call call, const bool worker) {
    if (methods.emplace(id, Route{std::move(call), worker}).second)
        return;
    std::fprintf(stderr, "The server has two handlers for %.*s.\n", static_cast<int>(name.size()), name.data());
    std::abort();
}

//! IXWebSocket sends its own URL as the origin, and a browser never sends a ws:// origin.
bool Server::allows(const std::string& origin) const {
    if (origin.empty() || origin.starts_with("ws://") || origin.starts_with("wss://"))
        return true;
    return std::ranges::find(options.origins, origin) != options.origins.end();
}

void Server::receive(const Channel& channel, const std::string& message) {
    if (channel->opcode != WS_OPCODE_BINARY) {
        refuse(*channel, 1003, "RmlKit sends binary messages only.");
        return;
    }
    if (message.size() > options.maxMessageSize) {
        refuse(*channel, 1009, "The message is too large.");
        return;
    }
    const std::expected<Message, Core::Error> decoded = decodeMessage(asBytes(message));
    const std::shared_ptr<Session> session = sessionOf(*channel);
    if (decoded && decoded->header.kind == Kind::Resume && session) {
        const std::optional<std::string> token = decode<std::string>(decoded->payload);
        if (!token) {
            refuse(*channel, 1002, "The app sent a token that the server cannot read.");
            return;
        }
        session->resume(*token);
        return;
    }
    if (!decoded || decoded->header.kind != Kind::Request || !session) {
        refuse(*channel, 1002, "A client sends requests and tokens only.");
        return;
    }
    const auto method = methods.find(decoded->header.id);
    if (method == methods.end()) {
        sendBytesTo(*channel,
                    encodeFailure(decoded->header.call,
                                  {"unknown-method", "The server has no handler for this request. The app and the server may use different contracts."}));
        return;
    }
    Route& route = method->second;
    if (route.worker) {
        std::vector<std::byte> payload(decoded->payload.begin(), decoded->payload.end());
        postWork([&route, session, weak = std::weak_ptr(channel), call = decoded->header.call, payload = std::move(payload)] {
            const std::vector<std::byte> reply = route.call(*session, call, payload);
            if (const Channel alive = weak.lock())
                sendBytesTo(*alive, reply);
        });
        return;
    }
    std::vector<std::byte> reply;
    {
        const std::scoped_lock lock(handlerMutex);
        reply = route.call(*session, decoded->header.call, decoded->payload);
    }
    sendBytesTo(*channel, reply);
}

Server::Group& Server::currentGroup() {
    hv::EventLoop* const loop = hv::tlsEventLoop();
    const std::scoped_lock lock(groupMutex);
    std::unique_ptr<Group>& group = groups[loop];
    if (!group)
        group = std::make_unique<Group>(Group{.loop = loop, .channels = {}});
    return *group;
}

void Server::sendWhere(std::vector<std::byte> bytes, Filter filter) {
    const auto shared = std::make_shared<const std::vector<std::byte>>(std::move(bytes));
    forEachSession([shared, filter = std::move(filter)](Session& session) {
        if (!filter || filter(session))
            session.sendBytes(*shared);
    });
}

void Server::forEachSession(std::function<void(Session&)> action) {
    const auto runOnGroup = [action = std::move(action)](const Group& group) {
        const std::vector<Channel> receivers(group.channels.begin(), group.channels.end());
        for (const Channel& channel : receivers)
            if (const std::shared_ptr<Session> session = sessionOf(*channel))
                action(*session);
    };
    hv::EventLoop* const current = hv::tlsEventLoop();
    const Group* own = nullptr;
    {
        const std::scoped_lock lock(groupMutex);
        for (const auto& [loop, group] : groups)
            if (loop == current)
                own = group.get();
            else
                loop->queueInLoop([runOnGroup, target = group.get()] {
                    runOnGroup(*target);
                });
    }
    //! A send can close a channel, and onclose locks groupMutex.
    if (own)
        runOnGroup(*own);
}

std::string Session::user() const {
    const std::scoped_lock lock(mutex);
    return userId;
}

TokenOwner Session::owner() const {
    const std::scoped_lock lock(mutex);
    return {userId, roleValue};
}

std::optional<std::int64_t> Session::subject() const {
    const std::scoped_lock lock(mutex);
    return subjectValue;
}

void Session::loginAs(std::string user, const std::int64_t role, const std::optional<std::int64_t> subject) {
    std::string token = newToken();
    std::string newKey = tokenKey(token);
    std::string oldKey;
    {
        const std::scoped_lock lock(mutex);
        oldKey = std::exchange(key, newKey);
        userId = user;
        roleValue = role;
        subjectValue = subject;
    }
    {
        const std::scoped_lock lock(server.handlerMutex);
        if (!oldKey.empty())
            server.options.sessions->erase(oldKey);
        server.options.sessions->save(newKey, {user, role}, std::chrono::system_clock::now() + server.options.sessionLifetime);
    }
    sendSession({std::move(token), std::move(user)});
}

void Session::logout() {
    std::string oldKey;
    {
        const std::scoped_lock lock(mutex);
        oldKey = std::exchange(key, {});
        userId.clear();
        roleValue = 0;
        subjectValue.reset();
    }
    if (!oldKey.empty()) {
        const std::scoped_lock lock(server.handlerMutex);
        server.options.sessions->erase(oldKey);
    }
    sendSession({});
}

void Session::forget() {
    {
        const std::scoped_lock lock(mutex);
        key.clear();
        userId.clear();
        roleValue = 0;
        subjectValue.reset();
    }
    sendSession({});
}

void Session::resume(const std::string& token) {
    const std::string resumedKey = tokenKey(token);
    std::optional<TokenOwner> found;
    {
        const std::scoped_lock lock(server.handlerMutex);
        found = server.options.sessions->find(resumedKey);
    }
    {
        const std::scoped_lock lock(mutex);
        key = found ? resumedKey : std::string();
        userId = found ? found->user : std::string();
        roleValue = found ? found->role : 0;
        subjectValue.reset();
    }
    sendSession(found ? SessionInfo{token, found->user} : SessionInfo{});
}

void Session::sendSession(const SessionInfo& info) {
    sendBytes(encodeMessage({.kind = Kind::Session}, info));
}

void Session::sendBytes(const std::vector<std::byte>& bytes) {
    if (const std::shared_ptr<hv::WebSocketChannel> alive = channel.lock())
        sendBytesTo(*alive, bytes);
}

}
