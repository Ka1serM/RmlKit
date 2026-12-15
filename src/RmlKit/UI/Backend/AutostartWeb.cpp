#include "RmlKit/UI/Backend/Autostart.h"

namespace RmlKit::UI {

namespace {

bool background = false;

}

bool startedInBackground() {
    return background;
}

void readStartArguments(const int argc, char** argv) {
    for (int index = 1; index < argc; ++index)
        if (argv[index] == backgroundArgument)
            background = true;
}

std::expected<bool, Core::Error> isAutostartOn(const Rml::String&) {
    return false;
}

std::expected<void, Core::Error> setAutostart(const Rml::String&, bool) {
    return Core::fail("autostart", "A web page cannot start with the system.");
}

}
