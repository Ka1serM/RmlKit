#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "RmlKit/UI/Backend/Tool.h"

namespace ix {
class HttpServer;
}

namespace RmlKit::UI {

//! A Model Context Protocol server on http://127.0.0.1:port/mcp that gives the tools to scripts and agents; every request runs on the UI thread.
class McpServer {
public:
    McpServer(std::uint16_t port, std::string name, const std::vector<Tool>& tools);
    ~McpServer();
    McpServer(const McpServer&) = delete;
    McpServer& operator=(const McpServer&) = delete;

private:
    struct Closing {
        std::mutex mutex;
        std::condition_variable changed;
        bool closed = false;
    };

    using Done = std::function<void(nlohmann::json response)>;

    void answer(const nlohmann::json& message, Done done) const;
    void callTool(const nlohmann::json& id, const nlohmann::json& params, Done done) const;

    std::string name;
    const std::vector<Tool>& tools;
    std::shared_ptr<Closing> closing = std::make_shared<Closing>();
    std::unique_ptr<ix::HttpServer> http;
};

}
