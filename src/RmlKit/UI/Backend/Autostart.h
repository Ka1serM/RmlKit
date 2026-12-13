#pragma once

#include <expected>

#include <RmlUi/Core/Types.h>

#include "RmlKit/Core/Error.h"

namespace RmlKit::UI {

//! Whether the app starts when the user logs in. The id names the app, as AppIdentity::id does: on Linux the launcher in the autostart folder, on Windows the value in the Run key of the user.
std::expected<bool, Core::Error> isAutostartOn(const Rml::String& id);
std::expected<void, Core::Error> setAutostart(const Rml::String& id, bool on);

}
