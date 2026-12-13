#include "RmlKit/Rpc/ClientSocket.h"

#include <vector>

#include <ixwebsocket/IXNetSystem.h>

#include "RmlKit/Rpc/SystemTls.h"

namespace RmlKit::Rpc {

Client::Socket::Socket(Client& client, const std::string& url) : client(client) {
    ix::initNetSystem();
    socket.setUrl(url);
    socket.setTLSOptions(systemTlsOptions());
    socket.setMaxWaitBetweenReconnectionRetries(2000);
    socket.setOnMessageCallback([this](const ix::WebSocketMessagePtr& message) {
        switch (message->type) {
        case ix::WebSocketMessageType::Open:
            this->client.post([](Client& client) { client.opened(); });
            break;
        case ix::WebSocketMessageType::Close:
            this->client.post([reason = message->closeInfo.reason](Client& client) { client.closed(reason); });
            break;
        case ix::WebSocketMessageType::Error:
            this->client.post([reason = message->errorInfo.reason](Client& client) { client.closed(reason); });
            break;
        case ix::WebSocketMessageType::Message: {
            const auto* data = reinterpret_cast<const std::byte*>(message->str.data());
            this->client.post([bytes = std::vector<std::byte>(data, data + message->str.size())](Client& client) { client.received(bytes); });
            break;
        }
        default:
            break;
        }
    });
    socket.start();
}

Client::Socket::~Socket() {
    socket.stop();
    ix::uninitNetSystem();
}

void Client::Socket::send(const std::span<const std::byte> bytes) {
    socket.sendBinary(ix::IXWebSocketSendData(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

}
