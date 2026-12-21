#pragma once

#include <cstdint>

namespace RmlKit::UI {

//! The arguments the process starts with; enterMainCallbacks reads them before the app starts.
struct StartArguments {
    //! The autostart entry passes --background, so an app with a tray starts without its window.
    bool background = false;
    //! --mcp=<port> serves the tools of the app over MCP on 127.0.0.1, so an agent or a test script can drive it; 0 is off.
    std::uint16_t mcpPort = 0;
};

const StartArguments& getStartArguments();
void readStartArguments(int argc, char** argv);

}
