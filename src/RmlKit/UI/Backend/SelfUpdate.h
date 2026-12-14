#pragma once

#include <expected>
#include <functional>

#include <RmlUi/Core/Types.h>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Core/StdGaps.h"

namespace RmlKit::UI {

using UpdateInstalled = std::move_only_function<void(std::expected<void, Core::Error>)>;

//! Downloads the executable at the URL over the file of the running app, and calls onInstalled on the UI thread. The app runs the old code until restartApp.
void installUpdate(const Rml::String& url, UpdateInstalled onInstalled);

//! Starts the executable file of the app again. The caller quits after it.
std::expected<void, Core::Error> restartApp();

}
