#include "RmlKit/UI/Backend/SelfUpdate.h"

#include <utility>

namespace RmlKit::UI {

void installUpdate(const Rml::String&, UpdateInstalled onInstalled) {
    std::move(onInstalled)(Core::fail("update", "A web page loads the new version when it reloads."));
}

std::expected<void, Core::Error> restartApp() {
    return Core::fail("update", "A web page loads the new version when it reloads.");
}

}
