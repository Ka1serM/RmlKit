#pragma once

#include <cstddef>
#include <span>
#include <string>

#if PLATFORM_WEB
#include <emscripten/websocket.h>
#else
#include <ixwebsocket/IXWebSocket.h>
#endif

#include "RmlKit/Rpc/Client.h"

namespace RmlKit::Rpc {

class Client::Socket final {
public:
    Socket(Client& client, const std::string& url);
    ~Socket();
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    void send(std::span<const std::byte> bytes);

private:
    Client& client;
#if PLATFORM_WEB
    void connect();
    void reconnectLater();
    void reconnectNow();
    void visibilityChanged(bool hidden);

    std::string url;
    EMSCRIPTEN_WEBSOCKET_T socket = 0;
    int reconnectTimer = 0;
    double hiddenAt = 0.0;
#else
    ix::WebSocket socket;
#endif
};

}
