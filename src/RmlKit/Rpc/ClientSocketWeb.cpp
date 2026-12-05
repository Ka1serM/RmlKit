#include "RmlKit/Rpc/ClientSocket.h"

#include <string>
#include <vector>

#include <emscripten/eventloop.h>

//! NOLINTNEXTLINE(readability-identifier-naming) The name is an emscripten JS library import from web/library.js.
extern "C" int rmlkit_socket_origin(char* buffer, int size);

namespace RmlKit::Rpc {

namespace {
constexpr double reconnectDelay = 1000.0;

//! A URL that starts with "/" goes to the host of the page, so a site behind TLS connects with wss://.
std::string resolve(const std::string& url) {
    if (!url.starts_with('/'))
        return url;
    const int size = rmlkit_socket_origin(nullptr, 0);
    //! The JS side writes a terminating zero after the text.
    std::string origin(static_cast<std::size_t>(size), '\0');
    rmlkit_socket_origin(origin.data(), size + 1);
    return origin + url;
}
}

Client::Socket::Socket(Client& client, const std::string& url) : client(client), url(resolve(url)) {
    connect();
}

Client::Socket::~Socket() {
    if (reconnectTimer)
        emscripten_clear_timeout(reconnectTimer);
    if (!socket)
        return;
    emscripten_websocket_close(socket, 1000, "");
    emscripten_websocket_delete(socket);
}

void Client::Socket::send(const std::span<const std::byte> bytes) {
    emscripten_websocket_send_binary(socket, const_cast<std::byte*>(bytes.data()), static_cast<uint32_t>(bytes.size()));
}

void Client::Socket::connect() {
    reconnectTimer = 0;
    EmscriptenWebSocketCreateAttributes attributes;
    emscripten_websocket_init_create_attributes(&attributes);
    attributes.url = url.c_str();
    attributes.createOnMainThread = false;
    socket = emscripten_websocket_new(&attributes);
    if (socket <= 0) {
        socket = 0;
        client.post([url = url](Client& client) { client.closed("The browser cannot open a WebSocket to " + url + "."); });
        reconnectLater();
        return;
    }
    emscripten_websocket_set_onopen_callback(socket, this, [](int, const EmscriptenWebSocketOpenEvent*, void* user) {
        static_cast<Socket*>(user)->client.post([](Client& client) { client.opened(); });
        return true;
    });
    emscripten_websocket_set_onmessage_callback(socket, this, [](int, const EmscriptenWebSocketMessageEvent* event, void* user) {
        if (event->isText)
            return true;
        const auto* data = reinterpret_cast<const std::byte*>(event->data);
        static_cast<Socket*>(user)->client.post([bytes = std::vector<std::byte>(data, data + event->numBytes)](Client& client) { client.received(bytes); });
        return true;
    });
    emscripten_websocket_set_onclose_callback(socket, this, [](int, const EmscriptenWebSocketCloseEvent* event, void* user) {
        Socket& self = *static_cast<Socket*>(user);
        self.client.post([reason = std::string(event->reason)](Client& client) { client.closed(reason); });
        emscripten_websocket_delete(self.socket);
        self.socket = 0;
        self.reconnectLater();
        return true;
    });
}

void Client::Socket::reconnectLater() {
    reconnectTimer = emscripten_set_timeout([](void* user) { static_cast<Socket*>(user)->connect(); }, reconnectDelay, this);
}

}
