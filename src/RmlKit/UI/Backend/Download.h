#pragma once

#include <expected>
#include <filesystem>
#include <functional>

#include <RmlUi/Core/Types.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Core/StdGaps.h"

namespace RmlKit::UI {

using DownloadFinished = std::move_only_function<void(std::expected<std::filesystem::path, Core::Error>)>;

//! The web build hands the URL to the browser and reports an empty path; the desktop build asks for a file and streams the body into it.
void download(SDL_Window* window, const Rml::String& url, const Rml::String& fileName, DownloadFinished onFinished);

}
