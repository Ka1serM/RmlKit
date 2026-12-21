#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <vector>

#include <NoorRHI/NoorRHI.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Types.h>
#include <SDL3/SDL_video.h>

#include "RmlKit/Core/Error.h"
#include "RmlKit/UI/Backend/Renderer.h"

namespace RmlKit::UI {

struct WindowOptions {
    Rml::String title = PRODUCT_NAME;
    int width = 1600;
    int height = 1056;
    int minimumWidth = 360;
    int minimumHeight = 480;
    SDL_Window* parent = nullptr;
    //! The Vulkan extensions of the device that the first window opens.
    const NoorRHI::ExtensionProvider* extensions = nullptr;
    //! Text outside text fields selects like a web page. A desktop app does not do this, and when it is off the window has no selection code at all.
    bool textSelection = PLATFORM_WEB;
    //! The window starts hidden, and the app shows it later.
    bool hidden = false;
};

//! Where the CPU time of the last frame of a window went, in milliseconds.
struct FrameTiming {
    //! Waits for a swapchain image, and builds the swapchain again after a resize.
    double acquire = 0.0;
    //! RmlUi makes its geometry, and the renderer records the commands.
    double record = 0.0;
    double submit = 0.0;
    double present = 0.0;
    //! Waits until the GPU may take the next frame, which vsync paces.
    double wait = 0.0;
};

struct ContextRemover {
    void operator()(Rml::Context* context) const noexcept;
};

using ContextPointer = std::unique_ptr<Rml::Context, ContextRemover>;

class Window final : public NoorRHI::SurfaceProvider {
public:
    //! A context that the frame draws, with its top left corner at origin, in pixels; later layers draw on top.
    struct Layer {
        Rml::Context& context;
        Rml::Vector2i origin;
    };

    //! The first window opens the shared device, because Vulkan needs a surface to choose a queue that presents.
    Window(NoorRHI::Device& device, const WindowOptions& options);
    ~Window() override;
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    //! run<App> sets the needs of the app before the first window opens the shared device.
    static void setDeviceNeeds(const NoorRHI::DeviceNeeds& needs) { deviceNeeds = needs; }

    SDL_Window* getNative() const { return window.get(); }
    SDL_WindowID getId() const { return SDL_GetWindowID(window.get()); }
    Renderer& getRenderer() { return renderer; }

    ContextPointer openContext(const Rml::String& name, Rml::TextInputHandler& textInput);
    bool drawable() const;
    bool maximized() const;
    Rml::Vector2i pixelSize() const;
    void render(std::span<const Layer> layers);
    using CaptureDone = std::function<void(std::expected<std::vector<std::byte>, Core::Error>)>;
    //! The next frame that renders gives its pixels to done as a PNG file.
    void capture(CaptureDone done) { captureDone = std::move(done); }
    const FrameTiming& getTiming() const { return timing; }

#if !PLATFORM_WEB
    std::uintptr_t getInstanceProcAddress() const override;
    std::vector<const char*> getInstanceExtensions() const override;
    std::uintptr_t createSurface(std::uintptr_t instance) const override;
    NoorRHI::SurfaceSource getSurfaceSource() const override;
#endif
    std::uint32_t getWidth() const override { return static_cast<std::uint32_t>(pixelSize().x); }
    std::uint32_t getHeight() const override { return static_cast<std::uint32_t>(pixelSize().y); }

private:
    static SDL_Window* create(const WindowOptions& options);
    //! The samples of the renderer layers: a phone screen is too dense for the edges to show the difference, and it has the least GPU time to give.
    static std::uint32_t getLayerSamples();
    static inline NoorRHI::DeviceNeeds deviceNeeds;
    void openDevice(const NoorRHI::ExtensionProvider* extensions);
    NoorRHI::Swapchain openSwapchain(const NoorRHI::ExtensionProvider* extensions);
    //! NoorRHI falls back to an opaque swapchain when the driver cannot compose alpha.
    static constexpr bool transparent = !PLATFORM_WEB;
    NoorRHI::Frame acquire();
    void waitForNextFrame();
    static std::expected<std::vector<std::byte>, Core::Error> encodeCapture(const NoorRHI::Image& image);

    struct WindowDeleter {
        void operator()(SDL_Window* window) const noexcept { SDL_DestroyWindow(window); }
    };

    std::unique_ptr<SDL_Window, WindowDeleter> window;
    NoorRHI::Device& device;
    NoorRHI::Swapchain swapchain;
    Renderer renderer;
    FrameTiming timing;
    CaptureDone captureDone;
};

}
