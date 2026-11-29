#include "RmlKit/UI/Backend/OpenLink.h"

extern "C" void rmlkit_open_link(const char* address);

namespace RmlKit::UI {

std::expected<void, Core::Error> openLink(const Rml::String& address) {
    rmlkit_open_link(address.c_str());
    return {};
}

}
