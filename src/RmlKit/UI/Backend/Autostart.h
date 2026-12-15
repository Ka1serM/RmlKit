#pragma once

#include <expected>
#include <string_view>

#include <RmlUi/Core/Types.h>

#include "RmlKit/Core/Error.h"

namespace RmlKit::UI {

//! Whether the app starts at login; the id is AppIdentity::id, the launcher in the autostart folder on Linux and the Run key value on Windows.
std::expected<bool, Core::Error> isAutostartOn(const Rml::String& id);
std::expected<void, Core::Error> setAutostart(const Rml::String& id, bool on);

//! The autostart entry passes this argument, so an app with a tray starts without its window.
inline constexpr std::string_view backgroundArgument = "--background";
//! Whether the process got backgroundArgument; enterMainCallbacks reads the arguments before the app starts.
bool startedInBackground();
void readStartArguments(int argc, char** argv);

}
