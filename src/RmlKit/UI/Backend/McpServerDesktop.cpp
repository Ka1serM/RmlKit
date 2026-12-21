#include "RmlKit/UI/Backend/McpServer.h"

#include <algorithm>
#include <format>
#include <optional>
#include <string_view>
#include <utility>

#include <RmlUi/Core/Log.h>
#include <ixwebsocket/IXHttpServer.h>
#include <ixwebsocket/IXNetSystem.h>

#include "RmlKit/UI/Backend/Dispatcher.h"
#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {

namespace {

using nlohmann::json;

ix::HttpResponsePtr httpResponse(const int status, const std::string& description, const std::string& body = {}) {
    ix::WebSocketHttpHeaders headers;
    if (!body.empty())
        headers["Content-Type"] = "application/json";
    return std::make_shared<ix::HttpResponse>(status, description, ix::HttpErrorCode::Ok, headers, body);
}

json rpcError(const json& id, const int code, const std::string_view message) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}};
}

json rpcResult(const json& id, json result) {
    return {{"jsonrpc", "2.0"}, {"id", id}, {"result", std::move(result)}};
}

//! A web page may send requests to 127.0.0.1, so only a page of this machine may call the tools.
bool isLocalOrigin(const std::string_view origin) {
    for (const std::string_view local : {"http://localhost", "http://127.0.0.1", "http://[::1]"})
        if (origin.starts_with(local) && (origin.size() == local.size() || origin[local.size()] == ':'))
            return true;
    return false;
}

bool hasType(const json& value, const std::string_view type) {
    if (type == "string")
        return value.is_string();
    if (type == "integer")
        return value.is_number_integer();
    if (type == "number")
        return value.is_number();
    if (type == "boolean")
        return value.is_boolean();
    if (type == "array")
        return value.is_array();
    return value.is_object();
}

std::optional<std::string> wrongValue(const std::string& name, const json& schema, const json& value) {
    const auto type = schema.find("type");
    if (type != schema.end() && !hasType(value, type->get<std::string>()))
        return std::format("The argument {} is not of the type {}", name, type->get<std::string>());
    const auto choices = schema.find("enum");
    if (choices != schema.end() && std::ranges::find(*choices, value) == choices->end())
        return std::format("The argument {} is not one of {}", name, choices->dump());
    const auto items = schema.find("items");
    if (items == schema.end() || !value.is_array())
        return std::nullopt;
    for (const json& item : value)
        if (auto wrong = wrongValue(name, *items, item))
            return wrong;
    return std::nullopt;
}

std::optional<std::string> wrongArguments(const json& schema, const json& arguments) {
    if (!arguments.is_object())
        return "The arguments are not an object";
    const auto required = schema.find("required");
    if (required != schema.end())
        for (const json& name : *required)
            if (!arguments.contains(name.get<std::string>()))
                return std::format("The argument {} is missing", name.get<std::string>());
    const auto properties = schema.find("properties");
    for (const auto& [name, value] : arguments.items()) {
        if (properties == schema.end() || !properties->contains(name))
            return std::format("The tool has no argument {}", name);
        if (auto wrong = wrongValue(name, (*properties)[name], value))
            return wrong;
    }
    return std::nullopt;
}

}

McpServer::McpServer(const std::uint16_t port, std::string name, const std::vector<Tool>& tools) : name(std::move(name)), tools(tools) {
    ix::initNetSystem();
    http = std::make_unique<ix::HttpServer>(port, "127.0.0.1");
    http->setOnConnectionCallback([this, closing = closing](const ix::HttpRequestPtr& request, const std::shared_ptr<ix::ConnectionState>&) {
        if (request->uri != "/mcp")
            return httpResponse(404, "Not Found");
        const auto origin = request->headers.find("Origin");
        if (origin != request->headers.end() && !isLocalOrigin(origin->second))
            return httpResponse(403, "Forbidden");
        if (request->method != "POST")
            return httpResponse(405, "Method Not Allowed");
        json message = json::parse(request->body, nullptr, false);
        if (message.is_discarded())
            return httpResponse(200, "OK", rpcError(nullptr, -32700, "The body is not JSON").dump());
        if (!message.is_object() || !message.contains("method"))
            return httpResponse(200, "OK", rpcError(nullptr, -32600, "The body is not a JSON-RPC request").dump());
        if (!message.contains("id"))
            return httpResponse(202, "Accepted");
        auto response = std::make_shared<std::optional<json>>();
        Dispatcher::postUi([this, message = std::move(message), response, closing] {
            answer(message, [response, closing](json value) {
                {
                    const std::scoped_lock lock(closing->mutex);
                    *response = std::move(value);
                }
                closing->changed.notify_all();
            });
        });
        std::unique_lock lock(closing->mutex);
        closing->changed.wait(lock, [&] {
            return closing->closed || response->has_value();
        });
        if (!response->has_value())
            return httpResponse(503, "Service Unavailable");
        return httpResponse(200, "OK", response->value().dump());
    });
    const auto [listening, error] = http->listen();
    if (!listening)
        fatal(std::format("The MCP server cannot listen on port {}: {}", port, error));
    http->start();
    Rml::Log::Message(Rml::Log::LT_INFO, "The MCP server listens on http://127.0.0.1:%u/mcp", unsigned{port});
}

McpServer::~McpServer() {
    {
        const std::scoped_lock lock(closing->mutex);
        closing->closed = true;
    }
    closing->changed.notify_all();
    http->stop();
    ix::uninitNetSystem();
}

void McpServer::answer(const json& message, Done done) const {
    const json& id = message["id"];
    const json& method = message["method"];
    const json params = message.contains("params") ? message["params"] : json::object();
    if (method == "initialize") {
        const auto version = params.find("protocolVersion");
        return done(rpcResult(id, {{"protocolVersion", version != params.end() ? *version : json("2025-06-18")},
                                   {"capabilities", {{"tools", json::object()}}},
                                   {"serverInfo", {{"name", name}, {"version", "1"}}}}));
    }
    if (method == "ping")
        return done(rpcResult(id, json::object()));
    if (method == "tools/list") {
        json list = json::array();
        for (const Tool& tool : tools)
            list.push_back({{"name", tool.name}, {"description", tool.description}, {"inputSchema", tool.inputSchema}});
        return done(rpcResult(id, {{"tools", std::move(list)}}));
    }
    if (method == "tools/call")
        return callTool(id, params, std::move(done));
    done(rpcError(id, -32601, std::format("The method {} is unknown", method.dump())));
}

void McpServer::callTool(const json& id, const json& params, Done done) const {
    const auto name = params.find("name");
    const auto tool = name != params.end() && name->is_string() ? std::ranges::find(tools, name->get<std::string>(), &Tool::name) : tools.end();
    if (tool == tools.end())
        return done(rpcError(id, -32602, "The tool is unknown"));
    const json arguments = params.contains("arguments") ? params["arguments"] : json::object();
    if (auto wrong = wrongArguments(tool->inputSchema, arguments))
        return done(rpcResult(id, toolError(*wrong)));
    tool->run(arguments, [id, done = std::move(done)](json result) {
        done(rpcResult(id, std::move(result)));
    });
}

}
