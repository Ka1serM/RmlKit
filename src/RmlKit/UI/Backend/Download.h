#pragma once

#include <expected>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>

#include <RmlUi/Core/Types.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Core/StdGaps.h"

namespace RmlKit::UI {

using DownloadFinished = std::move_only_function<void(std::expected<std::filesystem::path, Core::Error>)>;

//! The web build hands the URL to the browser and reports an empty path; the desktop build asks for a file and streams the body into it.
void download(SDL_Window* window, const Rml::String& url, const Rml::String& fileName, DownloadFinished onFinished);

//! Desktop only: streams the body into the target on the calling thread and fails on any status but 200.
std::expected<std::filesystem::path, Core::Error> downloadToFile(const Rml::String& url, const std::filesystem::path& target, const std::stop_token& stop);

//! Reads the whole body on the calling thread and fails on any status but 200. The web build blocks, so it runs only on a worker.
std::expected<std::string, Core::Error> downloadToMemory(const Rml::String& url, const std::stop_token& stop);

}
