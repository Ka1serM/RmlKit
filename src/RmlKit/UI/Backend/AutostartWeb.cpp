#include "RmlKit/UI/Backend/Autostart.h"

namespace RmlKit::UI {

std::expected<bool, Core::Error> isAutostartOn(const Rml::String&) {
    return false;
}

std::expected<void, Core::Error> setAutostart(const Rml::String&, bool) {
    return Core::fail("autostart", "A web page cannot start with the system.");
}

}
