#include "RmlKit/UI/Backend/StartArguments.h"

#include <charconv>
#include <format>
#include <string_view>

#include "RmlKit/UI/Backend/Autostart.h"
#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {

namespace {

StartArguments arguments;

std::uint16_t parsePort(const std::string_view text) {
    std::uint16_t port = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);
    if (error != std::errc() || end != text.data() + text.size() || port == 0)
        fatal(std::format("--mcp needs a port between 1 and 65535, not '{}'", text));
    return port;
}

}

const StartArguments& getStartArguments() {
    return arguments;
}

void readStartArguments(const int argc, char** argv) {
    constexpr std::string_view mcp = "--mcp=";
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == backgroundArgument)
            arguments.background = true;
        else if (argument.starts_with(mcp))
            arguments.mcpPort = parsePort(argument.substr(mcp.size()));
    }
}

}
