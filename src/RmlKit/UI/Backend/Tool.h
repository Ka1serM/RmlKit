#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace RmlKit::UI {

//! A command that a script or an agent calls through the MCP server; it runs on the UI thread and calls reply once, now or later.
struct Tool {
    using Reply = std::function<void(nlohmann::json result)>;

    std::string name;
    std::string description;
    //! The JSON schema of the arguments; the server checks the types of the given arguments against it before run.
    nlohmann::json inputSchema = nlohmann::json::object();
    std::function<void(const nlohmann::json& arguments, Reply reply)> run;
};

nlohmann::json toolText(std::string_view text);
nlohmann::json toolError(std::string_view message);
nlohmann::json toolImage(std::span<const std::byte> png);

}
