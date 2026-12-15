#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <NoorRHI/NoorRHI.h>
#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include "RmlKit/UI/Backend/RenderShaders.h"

namespace RmlKit::UI {

class ExternalTextureReader {
public:
    virtual void read(const Rml::String& key) = 0;

protected:
    ~ExternalTextureReader() = default;
};

//! What a frame of the renderer did, for the frame statistics.
struct RenderCounts {
    std::uint32_t draws = 0;
    std::uint32_t passes = 0;
    std::uint32_t layers = 0;
    std::uint32_t geometryUploads = 0;
    std::size_t uploadedBytes = 0;
    std::uint32_t textureUploads = 0;
    std::uint32_t targetRebuilds = 0;
    std::size_t liveGeometries = 0;
    std::size_t liveTextures = 0;
};

enum class TextureMode : std::uint32_t {
    Premultiplied = RenderShaders::premultipliedTexture,
    Straight = RenderShaders::straightTexture,
    MaskRed = RenderShaders::maskTexture,
    MaskGreen,
    MaskBlue,
    MaskAlpha,
};

struct DecodedImage {
    std::vector<Rml::byte> pixels;
    Rml::Vector2i dimensions;
};

//! Gives premultiplied RGBA pixels of a PNG or JPEG file, on any thread.
std::optional<DecodedImage> decodeImage(std::string_view file);

class Renderer final : public Rml::RenderInterface {
public:
    //! samples is 1 or 4, because WebGPU renders with no other count.
    Renderer(NoorRHI::Device& device, NoorRHI::ImageFormat targetFormat, std::uint32_t samples);
    ~Renderer() override;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    NoorRHI::Device& getDevice() const { return device; }
    NoorRHI::CommandList& record();
    Rml::TextureHandle addTexture(NoorRHI::Image image, TextureMode mode);
    const NoorRHI::Image& getTexture(Rml::TextureHandle handle) const { return textures.get(handle).image; }

    void beginFrame(const NoorRHI::Image& target);
    //! The contexts that render next draw with their top left corner at origin, in pixels of the frame.
    void setOrigin(Rml::Vector2i origin);
    NoorRHI::CommandList endFrame(const NoorRHI::Image& target);

    //! Counts since the last call; the live counts are those at the call.
    RenderCounts takeCounts();
    //! Timestamps measure each frame on the GPU, and the time arrives a few frames later.
    void setTimed(bool timed);
    double getGpuMilliseconds() const { return gpuMilliseconds; }
    //! The view draws a frame when a held target is idle for long enough, so a still page also gives its memory back.
    double nextReleaseDelay() const;

    void setExternalTextureReader(std::string_view prefix, ExternalTextureReader* reader);
    void addExternalTexture(const Rml::String& key, Rml::TextureHandle handle, Rml::Vector2i dimensions);
    void failExternalTexture(const Rml::String& key);
    bool readsExternalTexture(const Rml::String& source) const { return readingSources.contains(source); }
    void reloadExternalTextures();
    std::unordered_set<Rml::String> takeArrivedSources() { return std::exchange(arrivedSources, {}); }

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation, Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;

    Rml::TextureHandle LoadTexture(Rml::Vector2i& textureDimensions, const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i sourceDimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;

    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;

    void EnableClipMask(bool enable) override;
    void RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation) override;

    void SetTransform(const Rml::Matrix4f* transform) override;

    Rml::LayerHandle PushLayer() override;
    void CompositeLayers(Rml::LayerHandle source, Rml::LayerHandle destination, Rml::BlendMode blendMode,
                         Rml::Span<const Rml::CompiledFilterHandle> filters) override;
    void PopLayer() override;

    Rml::TextureHandle SaveLayerAsTexture() override;
    Rml::CompiledFilterHandle SaveLayerAsMaskImage() override;

    Rml::CompiledFilterHandle CompileFilter(const Rml::String& name, const Rml::Dictionary& parameters) override;
    void ReleaseFilter(Rml::CompiledFilterHandle filter) override;

    Rml::CompiledShaderHandle CompileShader(const Rml::String& name, const Rml::Dictionary& parameters) override;
    void RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation, Rml::TextureHandle texture) override;
    void ReleaseShader(Rml::CompiledShaderHandle shader) override;

private:
    template <class T>
    class Slots {
    public:
        std::uintptr_t add(T value) {
            if (free.empty()) {
                items.emplace_back(std::move(value));
                return items.size();
            }
            const std::uintptr_t handle = free.back();
            free.pop_back();
            items[handle - 1].emplace(std::move(value));
            return handle;
        }
        T& get(const std::uintptr_t handle) { return *items[handle - 1]; }
        const T& get(const std::uintptr_t handle) const { return *items[handle - 1]; }
        void remove(const std::uintptr_t handle) {
            items[handle - 1].reset();
            free.push_back(handle);
        }
        std::size_t size() const { return items.size() - free.size(); }

    private:
        std::vector<std::optional<T>> items;
        std::vector<std::uintptr_t> free;
    };

    enum class Program : std::uint8_t {
        Color,
        ColorClipped,
        Texture,
        TextureClipped,
        Gradient,
        GradientClipped,
        MaskReplace,
        MaskIncrement,
        StencilFill,
        Composite,
        CompositeClipped,
        CompositeReplace,
        CompositeReplaceClipped,
        Copy,
        CopyBlended,
        Clear,
        ColorMatrix,
        BlendMask,
        Blur,
        DropShadow,
        Count,
    };

    enum class FilterType : std::uint8_t { Opacity, Blur, DropShadow, ColorMatrix, MaskImage };

    struct Geometry {
        NoorRHI::Buffer<Rml::Vertex> vertices;
        NoorRHI::Buffer<int> indices;
        std::uint32_t indexCount = 0;
    };

    struct Filter {
        FilterType type = FilterType::Opacity;
        float value = 0.0f;
        Rml::Vector2f offset;
        NoorRHI::float4 color;
        std::array<NoorRHI::float4, 4> colorMatrix{};
    };

    struct Gradient {
        std::uint32_t function = 0;
        Rml::Vector2f start;
        Rml::Vector2f vector;
        NoorRHI::Buffer<NoorRHI::float4> colors;
        NoorRHI::Buffer<float> positions;
        std::uint32_t stopCount = 0;
    };

    struct Texture {
        NoorRHI::Image image;
        TextureMode mode = TextureMode::Premultiplied;
        NoorRHI::BindGroup group;
    };

    struct PassGroup {
        NoorRHI::Image texture;
        NoorRHI::Image mask;
        NoorRHI::BindGroup group;
    };

    struct UploadedTexture {
        Rml::TextureHandle handle;
        Rml::Vector2i dimensions;
    };

    void openPipelines();
    void openTargets(Rml::Vector2i size);
    NoorRHI::Image openImage(Rml::Vector2i size, NoorRHI::ImageFormat format, NoorRHI::ImageUsage usage, std::uint32_t samples) const;

    void draw(const NoorRHI::Image& target, Program program, const NoorRHI::Image& texture, const RenderShaders::PassArguments& arguments);
    void draw(const NoorRHI::Image& target, Program program, const NoorRHI::Image& texture, const NoorRHI::Image& mask,
              const RenderShaders::PassArguments& arguments);
    const NoorRHI::BindGroup& getPassGroup(const NoorRHI::Image& texture, const NoorRHI::Image& mask);
    void drawGeometry(Program program, Rml::CompiledGeometryHandle geometry, const NoorRHI::BindGroup& group, RenderShaders::GeometryArguments arguments);
    RenderShaders::GeometryArguments describeGeometry(Rml::Vector2f translation) const;
    void fillStencil(std::uint32_t value);
    void beginPass(const NoorRHI::Image& target, bool clear = false);
    bool isLayer(const NoorRHI::Image& image) const;
    void endPass();
    void applyScissor();
    void setScissor(std::optional<Rml::Rectanglei> region);
    void setStencilReference(std::uint32_t reference);
    void resolve(Rml::LayerHandle layer, Rml::Rectanglei area);
    const NoorRHI::Image& acquireLayer();
    void swapPostprocess();
    const NoorRHI::Image& getPostprocess(std::size_t index);
    const NoorRHI::Image& getBlendMask();
    void releaseIdleTargets();
    Program clipped(Program unclipped) const;
    Rml::Rectanglei getScissorOrViewport() const;

    static RenderShaders::PassArguments fullscreen();
    NoorRHI::float4 toClipRect(Rml::Rectanglei region) const;
    NoorRHI::float4 toUvRect(Rml::Rectanglei region) const;
    NoorRHI::float4 toLimits(Rml::Rectanglei region) const;

    void renderFilters(Rml::Span<const Rml::CompiledFilterHandle> filters);
    void blur(float sigma, const NoorRHI::Image& sourceDestination, const NoorRHI::Image& temporary, Rml::Rectanglei window);
    static std::array<NoorRHI::float4, 4> toRows(const Rml::Matrix4f& matrix);

    Rml::String sourceOf(const Rml::String& key) const { return prefix + key; }
    Rml::TextureHandle loadImageFile(Rml::Vector2i& textureDimensions, const Rml::String& source);

    NoorRHI::Device& device;
    NoorRHI::CommandList commands;
    //! The layers have the format of the window, so the last one resolves straight into the window image.
    NoorRHI::ImageFormat colorFormat;
    std::uint32_t layerSamples;
    std::array<NoorRHI::GraphicsPipeline, static_cast<std::size_t>(Program::Count)> pipelines;
    NoorRHI::Sampler repeatSampler;
    NoorRHI::Sampler clampSampler;

    Slots<Texture> textures;
    Slots<Geometry> geometries;
    Slots<Filter> filters;
    Slots<Gradient> gradients;
    //! A pass group keeps its images alive, so the groups go when the targets change.
    std::vector<PassGroup> passGroups;

    Rml::Vector2i viewport;
    Rml::Vector2i origin;
    //! The targets past the first layer exist only while a page uses them, and go after a few seconds without use.
    std::vector<NoorRHI::Image> layers;
    std::vector<std::chrono::steady_clock::time_point> layerUses;
    std::size_t layerCount = 0;
    NoorRHI::Image stencil;
    std::array<NoorRHI::Image, 3> postprocess;
    std::array<std::chrono::steady_clock::time_point, 3> postprocessUses;
    NoorRHI::Image blendMask;
    std::chrono::steady_clock::time_point blendMaskUse;

    NoorRHI::Image passTarget;
    //! A pass on a layer has the stencil, and a pass on another image has none.
    bool passLayer = false;
    std::optional<Rml::Rectanglei> scissor;
    bool clipMask = false;
    std::uint32_t stencilTest = 1;
    std::uint32_t stencilReference = 0;
    Rml::Matrix4f projection;
    std::array<NoorRHI::float4, 4> transform{};
    //! A transform that only translates is kept out of transform, so textured geometry can snap to whole pixels.
    Rml::Vector2f shift;
    bool snapped = true;

    RenderCounts counts;
    //! A query is read three frames after it was written, when the GPU has finished it.
    std::array<NoorRHI::TimestampQuery, 3> timestamps;
    std::size_t timestampIndex = 0;
    bool timed = false;
    double gpuMilliseconds = 0.0;

    Rml::String prefix;
    ExternalTextureReader* reader = nullptr;
    std::unordered_map<Rml::String, UploadedTexture> uploadedTextures;
    std::unordered_set<Rml::String> readingSources;
    std::unordered_set<Rml::String> loadedKeys;
    std::unordered_set<Rml::String> arrivedSources;
    //! RmlUi releases the texture once per source, so ReleaseTexture keeps it.
    Rml::TextureHandle placeholder = {};
};

}
