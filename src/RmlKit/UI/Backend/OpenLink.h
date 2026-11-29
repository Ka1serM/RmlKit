#pragma once

#include <expected>

#include <RmlUi/Core/Types.h>

#include "RmlKit/Core/Error.h"

namespace RmlKit::UI {

//! The browser opens the address in a new tab, or in this tab when it blocks the new tab.
std::expected<void, Core::Error> openLink(const Rml::String& address);

}
