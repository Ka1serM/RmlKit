#include "RmlKit/UI/Backend/Window.h"

#include <cstdlib>
#include <filesystem>
#include <format>
#include <utility>
#include <vector>

#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_timer.h>

#include "RmlKit/Core/Utf8Path.h"
#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {
namespace {

std::filesystem::path userCacheDirectory() {
#if PLATFORM_WINDOWS
    if (const char* local = std::getenv("LOCALAPPDATA"); local && *local)
        return Core::pathFromUtf8(local);
#elif PLATFORM_LINUX
    if (const char* cache = std::getenv("XDG_CACHE_HOME"); cache && *cache)
        return Core::pathFromUtf8(cache);
    if (const char* home = std::getenv("HOME"); home && *home)
        return Core::pathFromUtf8(home) / ".cache";
#endif
    return {};
}

std::filesystem::path pipelineDirectory() {
    const std::filesystem::path cache = userCacheDirectory();
    if (cache.empty())
        return {};
    return cache / PRODUCT_NAME / "pipelines";
}

}

void ContextRemover::operator()(Rml::Context* context) const noexcept {
    Rml::RemoveContext(context->GetName());
    //! RmlUi keeps a render manager for each render interface, and it must let go of a window's renderer before the renderer goes.
    Rml::ReleaseRenderManagers();
}

Window::Window(NoorRHI::Device& device, const WindowOptions& options)
    : window(create(options)), device(device), swapchain(openSwapchain(options.extensions)), renderer(device, swapchain.getFormat(), getLayerSamples()) {}

Window::~Window() {
    if (auto idle = device.waitIdle(); !idle)
        fatal("The GPU did not finish its work", idle.error());
}

void Window::openDevice(const NoorRHI::ExtensionProvider* extensions) {
    if (auto result = device.open(
            {.applicationName = PRODUCT_NAME, .presentation = this, .extensions = extensions, .pipelineDirectory = pipelineDirectory(), .needs = deviceNeeds});
        !result)
        fatal("The GPU device cannot open", result.error());
}

NoorRHI::Swapchain Window::openSwapchain(const NoorRHI::ExtensionProvider* extensions) {
    if (!device)
        openDevice(extensions);
    NoorRHI::Swapchain opened;
    const NoorRHI::SwapchainDesc desc{.presentMode = NoorRHI::PresentMode::Vsync, .maxFramesInFlight = 2, .transparent = transparent};
    if (auto result = opened.open(device, *this, desc); !result)
        fatal("The swapchain cannot open", result.error());
    return opened;
}

ContextPointer Window::openContext(const Rml::String& name, Rml::TextInputHandler& textInput) {
    ContextPointer context(Rml::CreateContext(name, pixelSize(), &renderer, &textInput));
    if (!context)
        fatal(std::format("RmlUi cannot create the context {}", name));
    context->SetDensityIndependentPixelRatio(SDL_GetWindowDisplayScale(window.get()));
    return context;
}

//! A web page fills the browser tab, so it has no window corners to round.
bool Window::maximized() const {
    if (PLATFORM_WEB)
        return true;
    return SDL_GetWindowFlags(window.get()) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN);
}

bool Window::drawable() const {
    constexpr SDL_WindowFlags hidden = SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED;
    if (SDL_GetWindowFlags(window.get()) & hidden)
        return false;
    const Rml::Vector2i size = pixelSize();
    return size.x > 0 && size.y > 0;
}

Rml::Vector2i Window::pixelSize() const {
    Rml::Vector2i size;
    if (!SDL_GetWindowSizeInPixels(window.get(), &size.x, &size.y))
        fatal(std::format("SDL_GetWindowSizeInPixels failed: {}", SDL_GetError()));
    return size;
}

NoorRHI::Frame Window::acquire() {
    constexpr int attempts = 4;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        auto frame = swapchain.acquire();
        if (!frame)
            fatal("The swapchain cannot give a frame", frame.error());
        if (*frame)
            return std::move(*frame);
    }
    fatal("The swapchain gives no frame after a rebuild.");
}

void Window::render(const std::span<const Layer> layers) {
    const auto since = [](const Uint64 start) {
        return static_cast<double>(SDL_GetTicksNS() - start) / SDL_NS_PER_MS;
    };
    Uint64 start = SDL_GetTicksNS();
    NoorRHI::Frame frame = acquire();
    timing.acquire = since(start);
    start = SDL_GetTicksNS();
    const NoorRHI::Image& image = frame.getImage();
    renderer.beginFrame(image);
    for (const Layer& layer : layers) {
        renderer.setOrigin(layer.origin);
        layer.context.Render();
    }
    NoorRHI::CommandList commands = renderer.endFrame(image);
    timing.record = since(start);
    start = SDL_GetTicksNS();
    if (auto submitted = device.submit(std::move(commands)); !submitted)
        fatal("The GPU cannot run the frame", submitted.error());
    timing.submit = since(start);
    if (captureDone)
        std::exchange(captureDone, {})(encodeCapture(image));
    start = SDL_GetTicksNS();
    if (auto presented = swapchain.present(std::move(frame)); !presented)
        fatal("The swapchain cannot present the frame", presented.error());
    timing.present = since(start);
    start = SDL_GetTicksNS();
    waitForNextFrame();
    timing.wait = since(start);
}

std::expected<std::vector<std::byte>, Core::Error> Window::encodeCapture(const NoorRHI::Image& image) {
    const NoorRHI::ImageFormat format = image.getFormat();
    const bool bgra = format == NoorRHI::ImageFormat::Bgra8Unorm || format == NoorRHI::ImageFormat::Bgra8Srgb;
    const bool rgba = format == NoorRHI::ImageFormat::Rgba8Unorm || format == NoorRHI::ImageFormat::Rgba8Srgb;
    if (!bgra && !rgba)
        return Core::fail("capture", "The window format has no 8-bit RGBA layout to write as PNG.");
    const int width = static_cast<int>(image.getWidth());
    const int height = static_cast<int>(image.getHeight());
    std::vector<std::byte> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    if (auto downloaded = image.download(pixels); !downloaded)
        return Core::fail("capture", std::format("The frame cannot download: {}", downloaded.error().message));
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_CreateSurfaceFrom(width, height, bgra ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32, pixels.data(), width * 4), SDL_DestroySurface);
    if (!surface)
        return Core::fail("capture", std::format("SDL_CreateSurfaceFrom failed: {}", SDL_GetError()));
    const std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream(SDL_IOFromDynamicMem(), SDL_CloseIO);
    if (!stream || !SDL_SavePNG_IO(surface.get(), stream.get(), false))
        return Core::fail("capture", std::format("SDL_SavePNG_IO failed: {}", SDL_GetError()));
    const auto* data =
        static_cast<const std::byte*>(SDL_GetPointerProperty(SDL_GetIOProperties(stream.get()), SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, nullptr));
    const Sint64 size = SDL_GetIOSize(stream.get());
    if (!data || size <= 0)
        return Core::fail("capture", "The PNG stream is empty.");
    return std::vector<std::byte>(data, data + size);
}

//! On the web, a wait that yields between the resize of the canvas and its draw shows the cleared canvas.
void Window::waitForNextFrame() {
    if (auto ready = swapchain.wait(); !ready)
        fatal("The swapchain cannot wait for a frame", ready.error());
}

}
