#include "RmlKit/UI/Backend/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DecorationTypes.h>
#include <RmlUi/Core/Dictionary.h>
#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Math.h>
#include <plutovg.h>

#include "RenderShaders.slang.h"
#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {

namespace {

constexpr NoorRHI::ImageFormat stencilFormat = NoorRHI::ImageFormat::S8Uint;
constexpr std::chrono::seconds idleTargetLifetime{3};
constexpr std::size_t maxPassGroups = 32;
constexpr int blurWeightCount = static_cast<int>(RenderShaders::blurTaps / 2 + 1);

//! RmlUi gives texture bytes in RGBA order, and Safari and many Vulkan drivers present in BGRA, so a texture keeps only the sRGB encoding of the target.
NoorRHI::ImageFormat getTextureFormat(const NoorRHI::ImageFormat targetFormat) {
    if (targetFormat == NoorRHI::ImageFormat::Bgra8Srgb || targetFormat == NoorRHI::ImageFormat::Rgba8Srgb)
        return NoorRHI::ImageFormat::Rgba8Srgb;
    return NoorRHI::ImageFormat::Rgba8Unorm;
}

NoorRHI::float4 toFloat4(const Rml::ColourbPremultiplied color) {
    constexpr float scale = 1.0f / 255.0f;
    return {color.red * scale, color.green * scale, color.blue * scale, color.alpha * scale};
}

NoorRHI::Rect toRect(const Rml::Rectanglei region) {
    return {region.Left(), region.Top(), static_cast<std::uint32_t>(std::max(region.Width(), 0)), static_cast<std::uint32_t>(std::max(region.Height(), 0))};
}

void sigmaToParameters(const float desiredSigma, int& passLevel, float& sigma) {
    constexpr int maxPasses = 10;
    constexpr float maxSinglePassSigma = 3.0f;
    passLevel = std::clamp(Rml::Math::Log2(static_cast<int>(desiredSigma * (2.0f / maxSinglePassSigma))), 0, maxPasses);
    sigma = std::clamp(desiredSigma / static_cast<float>(1 << passLevel), 0.0f, maxSinglePassSigma);
}

NoorRHI::float4 blurWeights(const float sigma) {
    std::array<float, blurWeightCount> weights{};
    float normalization = 0.0f;
    for (int i = 0; i < blurWeightCount; ++i) {
        if (std::abs(sigma) < 0.1f)
            weights[i] = static_cast<float>(i == 0);
        else
            weights[i] = std::exp(-static_cast<float>(i * i) / (2.0f * sigma * sigma)) / (std::sqrt(2.0f * Rml::Math::RMLUI_PI) * sigma);
        normalization += (i == 0 ? 1.0f : 2.0f) * weights[i];
    }
    return {weights[0] / normalization, weights[1] / normalization, weights[2] / normalization, weights[3] / normalization};
}

}

std::optional<DecodedImage> decodeImage(const std::string_view file) {
    const std::unique_ptr<plutovg_surface_t, decltype(&plutovg_surface_destroy)> surface(
        plutovg_surface_load_from_image_data(file.data(), static_cast<int>(file.size())), plutovg_surface_destroy);
    if (!surface)
        return std::nullopt;
    const int width = plutovg_surface_get_width(surface.get());
    const int height = plutovg_surface_get_height(surface.get());
    const int stride = plutovg_surface_get_stride(surface.get());
    const unsigned char* const data = plutovg_surface_get_data(surface.get());
    DecodedImage image{.pixels = std::vector<Rml::byte>(static_cast<std::size_t>(width) * height * 4), .dimensions = {width, height}};
    Rml::byte* target = image.pixels.data();
    for (int y = 0; y < height; ++y) {
        const auto* const row = reinterpret_cast<const std::uint32_t*>(data + static_cast<std::ptrdiff_t>(y) * stride);
        for (int x = 0; x < width; ++x) {
            const std::uint32_t argb = row[x];
            *target++ = static_cast<Rml::byte>(argb >> 16);
            *target++ = static_cast<Rml::byte>(argb >> 8);
            *target++ = static_cast<Rml::byte>(argb);
            *target++ = static_cast<Rml::byte>(argb >> 24);
        }
    }
    return image;
}

Renderer::Renderer(NoorRHI::Device& device, const NoorRHI::ImageFormat targetFormat, const std::uint32_t samples)
    : device(device), commands(device), colorFormat(targetFormat), layerSamples(samples) {
    openPipelines();
    if (auto opened = repeatSampler.open(device, {.filter = NoorRHI::Filter::Linear}); !opened)
        fatal("The renderer cannot open a sampler", opened.error());
    const NoorRHI::SamplerDesc clamp{.filter = NoorRHI::Filter::Linear,
                                     .addressU = NoorRHI::AddressMode::ClampToEdge,
                                     .addressV = NoorRHI::AddressMode::ClampToEdge,
                                     .addressW = NoorRHI::AddressMode::ClampToEdge};
    if (auto opened = clampSampler.open(device, clamp); !opened)
        fatal("The renderer cannot open a sampler", opened.error());
    constexpr Rml::byte transparent[4] = {};
    placeholder = GenerateTexture({transparent, sizeof(transparent)}, {1, 1});
}

Renderer::~Renderer() = default;

void Renderer::openPipelines() {
    using NoorRHI::BlendMode;
    using NoorRHI::CompareOp;
    using NoorRHI::StencilOp;
    enum class Target : std::uint8_t { Layer, Postprocess };
    const NoorRHI::StencilState none;
    const NoorRHI::StencilState test{.compare = CompareOp::Equal, .pass = StencilOp::Keep};
    const NoorRHI::StencilState replace{.compare = CompareOp::Always, .pass = StencilOp::Replace};
    const NoorRHI::StencilState increment{.compare = CompareOp::Always, .pass = StencilOp::Increment};
    const auto open = [&](const Program program, const NoorRHI::Shader& vertex, const NoorRHI::Shader& fragment, const Target target, const BlendMode blend,
                          const NoorRHI::StencilState stencil, const bool colorWrite = true) {
        NoorRHI::GraphicsPipelineDesc desc{
            .vertex = vertex,
            .fragment = fragment,
            .state = {.cull = NoorRHI::CullMode::None, .blend = blend, .colorWrite = colorWrite, .stencil = stencil},
            .colorFormat = colorFormat,
        };
        if (target == Target::Layer) {
            desc.depthFormat = stencilFormat;
            desc.samples = layerSamples;
        }
        if (auto opened = pipelines[static_cast<std::size_t>(program)].openAsync(device, desc); !opened)
            fatal("The renderer cannot open a pipeline", opened.error());
    };
    const NoorRHI::Shader& geometry = RenderShaders::geometryMain;
    const NoorRHI::Shader& pass = RenderShaders::passMain;
    open(Program::Color, geometry, RenderShaders::colorMain, Target::Layer, BlendMode::PremultipliedAlpha, none);
    open(Program::ColorClipped, geometry, RenderShaders::colorMain, Target::Layer, BlendMode::PremultipliedAlpha, test);
    open(Program::Texture, geometry, RenderShaders::textureMain, Target::Layer, BlendMode::PremultipliedAlpha, none);
    open(Program::TextureClipped, geometry, RenderShaders::textureMain, Target::Layer, BlendMode::PremultipliedAlpha, test);
    open(Program::Gradient, geometry, RenderShaders::gradientMain, Target::Layer, BlendMode::PremultipliedAlpha, none);
    open(Program::GradientClipped, geometry, RenderShaders::gradientMain, Target::Layer, BlendMode::PremultipliedAlpha, test);
    open(Program::MaskReplace, geometry, RenderShaders::colorMain, Target::Layer, BlendMode::Opaque, replace, false);
    open(Program::MaskIncrement, geometry, RenderShaders::colorMain, Target::Layer, BlendMode::Opaque, increment, false);
    open(Program::StencilFill, pass, RenderShaders::clearMain, Target::Layer, BlendMode::Opaque, replace, false);
    open(Program::Composite, pass, RenderShaders::copyMain, Target::Layer, BlendMode::PremultipliedAlpha, none);
    open(Program::CompositeClipped, pass, RenderShaders::copyMain, Target::Layer, BlendMode::PremultipliedAlpha, test);
    open(Program::CompositeReplace, pass, RenderShaders::copyMain, Target::Layer, BlendMode::Opaque, none);
    open(Program::CompositeReplaceClipped, pass, RenderShaders::copyMain, Target::Layer, BlendMode::Opaque, test);
    open(Program::Copy, pass, RenderShaders::copyMain, Target::Postprocess, BlendMode::Opaque, none);
    open(Program::CopyBlended, pass, RenderShaders::copyMain, Target::Postprocess, BlendMode::PremultipliedAlpha, none);
    open(Program::Clear, pass, RenderShaders::clearMain, Target::Postprocess, BlendMode::Opaque, none);
    open(Program::ColorMatrix, pass, RenderShaders::colorMatrixMain, Target::Postprocess, BlendMode::Opaque, none);
    open(Program::BlendMask, pass, RenderShaders::blendMaskMain, Target::Postprocess, BlendMode::Opaque, none);
    open(Program::Blur, pass, RenderShaders::blurMain, Target::Postprocess, BlendMode::Opaque, none);
    open(Program::DropShadow, pass, RenderShaders::dropShadowMain, Target::Postprocess, BlendMode::Opaque, none);
    for (const NoorRHI::GraphicsPipeline& pipeline : pipelines)
        if (auto compiled = pipeline.wait(); !compiled)
            fatal("The renderer cannot compile a pipeline", compiled.error());
}

NoorRHI::Image Renderer::openImage(const Rml::Vector2i size, const NoorRHI::ImageFormat format, const NoorRHI::ImageUsage usage,
                                   const std::uint32_t samples) const {
    NoorRHI::Image image;
    const NoorRHI::ImageDesc desc{
        .width = static_cast<std::uint32_t>(size.x), .height = static_cast<std::uint32_t>(size.y), .format = format, .usage = usage, .samples = samples};
    if (auto opened = image.open(device, desc); !opened)
        fatal(std::format("The renderer cannot open a {} x {} image", size.x, size.y), opened.error());
    return image;
}

void Renderer::openTargets(const Rml::Vector2i size) {
    endPass();
    ++counts.targetRebuilds;
    viewport = size;
    passGroups.clear();
    layers.clear();
    layerUses.clear();
    stencil = {};
    postprocess = {};
    blendMask = {};
    //! NoorRHI frees an image only when the lists open at its release close, so the open list goes now and the new targets reuse the old memory.
    if (auto submitted = device.submit(std::exchange(commands, NoorRHI::CommandList(device))); !submitted)
        fatal("The renderer cannot submit the commands before it resizes", submitted.error());
    stencil = openImage(size, stencilFormat, NoorRHI::ImageUsage::DepthAttachment, layerSamples);
}

const NoorRHI::Image& Renderer::getPostprocess(const std::size_t index) {
    postprocessUses[index] = std::chrono::steady_clock::now();
    if (!postprocess[index])
        postprocess[index] = openImage(viewport, colorFormat, NoorRHI::ImageUsage::ColorAttachment | NoorRHI::ImageUsage::Sampled, 1);
    return postprocess[index];
}

const NoorRHI::Image& Renderer::getBlendMask() {
    blendMaskUse = std::chrono::steady_clock::now();
    if (!blendMask)
        blendMask = openImage(viewport, colorFormat, NoorRHI::ImageUsage::ColorAttachment | NoorRHI::ImageUsage::Sampled, 1);
    return blendMask;
}

void Renderer::releaseIdleTargets() {
    const std::chrono::steady_clock::time_point oldest = std::chrono::steady_clock::now() - idleTargetLifetime;
    bool released = false;
    while (layers.size() > 1 && layerUses.back() < oldest) {
        layers.pop_back();
        layerUses.pop_back();
        released = true;
    }
    for (std::size_t index = 0; index < postprocess.size(); ++index) {
        if (postprocess[index] && postprocessUses[index] < oldest) {
            postprocess[index] = {};
            released = true;
        }
    }
    if (blendMask && blendMaskUse < oldest) {
        blendMask = {};
        released = true;
    }
    if (released)
        passGroups.clear();
}

double Renderer::nextReleaseDelay() const {
    std::chrono::steady_clock::time_point last = std::chrono::steady_clock::time_point::max();
    if (layers.size() > 1)
        last = layerUses.back();
    for (std::size_t index = 0; index < postprocess.size(); ++index)
        if (postprocess[index])
            last = std::min(last, postprocessUses[index]);
    if (blendMask)
        last = std::min(last, blendMaskUse);
    if (last == std::chrono::steady_clock::time_point::max())
        return std::numeric_limits<double>::infinity();
    return std::chrono::duration<double>(last + idleTargetLifetime - std::chrono::steady_clock::now()).count();
}

NoorRHI::CommandList& Renderer::record() {
    endPass();
    return commands;
}

Rml::TextureHandle Renderer::addTexture(NoorRHI::Image image, const TextureMode mode) {
    ++counts.textureUploads;
    NoorRHI::BindGroup group;
    if (auto opened = group.open(device, RenderShaders::Textures{image, image, repeatSampler}); !opened)
        fatal("The renderer cannot bind a texture", opened.error());
    return textures.add({std::move(image), mode, std::move(group)});
}

void Renderer::beginFrame(const NoorRHI::Image& target) {
    const Rml::Vector2i size{static_cast<int>(target.getWidth()), static_cast<int>(target.getHeight())};
    if (size != viewport)
        openTargets(size);
    releaseIdleTargets();
    setOrigin({});
    scissor.reset();
    clipMask = false;
    stencilTest = 1;
    layerCount = 0;
    if (timed) {
        NoorRHI::TimestampQuery& query = timestamps[timestampIndex];
        if (query)
            gpuMilliseconds = query.getMilliseconds();
        else if (auto opened = query.open(device); !opened)
            fatal("The renderer cannot open a timestamp query", opened.error());
        commands.beginTimestamp(query);
    }
    //! A layer of one sample needs no resolve, so the base layer is the target, and a phone writes each pixel once.
    if (layerSamples == 1) {
        if (layers.empty()) {
            layers.emplace_back();
            layerUses.emplace_back();
        }
        layers[0] = target;
    }
    const NoorRHI::Image& base = acquireLayer();
    ++counts.passes;
    commands.beginRender({.color = &base, .depth = &stencil, .clear = true, .clearColor = {0.0f, 0.0f, 0.0f, 0.0f}});
    passTarget = base;
    passLayer = true;
    applyScissor();
    commands.setStencilReference(stencilReference);
}

void Renderer::setOrigin(const Rml::Vector2i newOrigin) {
    origin = newOrigin;
    const Rml::Matrix4f frame = Rml::Matrix4f::ProjectOrtho(0.0f, static_cast<float>(viewport.x), static_cast<float>(viewport.y), 0.0f, -10000.0f, 10000.0f);
    projection = frame * Rml::Matrix4f::Translate(static_cast<float>(origin.x), static_cast<float>(origin.y), 0.0f);
    SetTransform(nullptr);
}

NoorRHI::CommandList Renderer::endFrame(const NoorRHI::Image& target) {
    //! The last pass of the base layer resolves into the target, or is the target, and drops the stencil, which the next frame clears.
    if (layerSamples > 1) {
        beginPass(layers[0]);
        commands.endRender({.resolve = &target, .keepColor = false, .keepDepth = false});
        passTarget = {};
    } else if (passTarget == layers[0]) {
        commands.endRender({.keepDepth = false});
        passTarget = {};
    } else {
        endPass();
    }
    if (layerSamples == 1)
        layers[0] = {};
    layerCount = 0;
    if (timed) {
        commands.endTimestamp(timestamps[timestampIndex]);
        timestampIndex = (timestampIndex + 1) % timestamps.size();
    }
    return std::exchange(commands, NoorRHI::CommandList(device));
}

//! A pass that clears its layer keeps the stencil, which all layers share.
void Renderer::beginPass(const NoorRHI::Image& target, const bool clear) {
    if (passTarget == target && !clear)
        return;
    endPass();
    const bool layer = isLayer(target);
    ++counts.passes;
    commands.beginRender({.color = &target, .depth = layer ? &stencil : nullptr, .clear = clear, .clearColor = {0.0f, 0.0f, 0.0f, 0.0f}, .loadDepth = true});
    passTarget = target;
    passLayer = layer;
    applyScissor();
    if (layer)
        commands.setStencilReference(stencilReference);
}

bool Renderer::isLayer(const NoorRHI::Image& image) const {
    return std::ranges::any_of(layers, [&](const NoorRHI::Image& layer) {
        return layer == image;
    });
}

void Renderer::endPass() {
    if (!passTarget)
        return;
    commands.endRender();
    passTarget = {};
}

void Renderer::applyScissor() {
    if (!passTarget)
        return;
    if (!scissor)
        return commands.setScissor(std::nullopt);
    commands.setScissor(toRect(*scissor));
}

void Renderer::setScissor(const std::optional<Rml::Rectanglei> region) {
    scissor = region && region->Valid() ? region : std::nullopt;
    applyScissor();
}

void Renderer::setStencilReference(const std::uint32_t reference) {
    stencilReference = reference;
    if (passTarget && passLayer)
        commands.setStencilReference(reference);
}

void Renderer::swapPostprocess() {
    endPass();
    std::swap(postprocess[0], postprocess[1]);
    std::swap(postprocessUses[0], postprocessUses[1]);
}

void Renderer::resolve(const Rml::LayerHandle layer, const Rml::Rectanglei area) {
    //! The target cannot be sampled, so the base layer copies as a whole.
    if (layerSamples == 1 && layer == 0) {
        endPass();
        commands.copy(layers[0], getPostprocess(0));
        return;
    }
    if (layerSamples == 1) {
        const std::optional<Rml::Rectanglei> kept = std::exchange(scissor, area);
        draw(getPostprocess(0), Program::Copy, layers[layer], fullscreen());
        endPass();
        scissor = kept;
        return;
    }
    endPass();
    ++counts.passes;
    commands.beginRender({.color = &layers[layer], .resolve = &getPostprocess(0), .area = toRect(area), .clear = false});
    commands.endRender();
}

Renderer::Program Renderer::clipped(const Program unclipped) const {
    if (!clipMask)
        return unclipped;
    return static_cast<Program>(static_cast<std::uint8_t>(unclipped) + 1);
}

Rml::Rectanglei Renderer::getScissorOrViewport() const {
    return scissor.value_or(Rml::Rectanglei::FromSize(viewport));
}

NoorRHI::float4 Renderer::toClipRect(const Rml::Rectanglei region) const {
    const NoorRHI::float4 uv = toUvRect(region);
    return {uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, uv.z * 2.0f - 1.0f, 1.0f - uv.w * 2.0f};
}

NoorRHI::float4 Renderer::toUvRect(const Rml::Rectanglei region) const {
    const Rml::Vector2f size(viewport);
    return {static_cast<float>(region.Left()) / size.x, static_cast<float>(region.Top()) / size.y, static_cast<float>(region.Right()) / size.x,
            static_cast<float>(region.Bottom()) / size.y};
}

NoorRHI::float4 Renderer::toLimits(const Rml::Rectanglei region) const {
    const Rml::Vector2f size(viewport);
    const Rml::Vector2f min = (Rml::Vector2f(region.p0) + Rml::Vector2f(0.5f)) / size;
    const Rml::Vector2f max = (Rml::Vector2f(region.p1) - Rml::Vector2f(0.5f)) / size;
    return {min.x, min.y, max.x, max.y};
}

RenderShaders::PassArguments Renderer::fullscreen() {
    return {.target = {-1.0f, 1.0f, 1.0f, -1.0f}, .source = {0.0f, 0.0f, 1.0f, 1.0f}, .opacity = 1.0f};
}

std::array<NoorRHI::float4, 4> Renderer::toRows(const Rml::Matrix4f& matrix) {
    const Rml::RowMajorMatrix4f rows(matrix);
    const float* const values = rows.data();
    std::array<NoorRHI::float4, 4> result;
    for (std::size_t row = 0; row < result.size(); ++row)
        result[row] = {values[row * 4], values[row * 4 + 1], values[row * 4 + 2], values[row * 4 + 3]};
    return result;
}

const NoorRHI::BindGroup& Renderer::getPassGroup(const NoorRHI::Image& texture, const NoorRHI::Image& mask) {
    for (const PassGroup& cached : passGroups)
        if (cached.texture == texture && cached.mask == mask)
            return cached.group;
    if (passGroups.size() >= maxPassGroups)
        passGroups.clear();
    PassGroup& added = passGroups.emplace_back(PassGroup{.texture = texture, .mask = mask});
    if (auto opened = added.group.open(device, RenderShaders::Textures{texture, mask, clampSampler}); !opened)
        fatal("The renderer cannot bind the textures of a pass", opened.error());
    return added.group;
}

void Renderer::draw(const NoorRHI::Image& target, const Program program, const NoorRHI::Image& texture, const RenderShaders::PassArguments& arguments) {
    draw(target, program, texture, texture, arguments);
}

void Renderer::draw(const NoorRHI::Image& target, const Program program, const NoorRHI::Image& texture, const NoorRHI::Image& mask,
                    const RenderShaders::PassArguments& arguments) {
    const NoorRHI::BindGroup& group = getPassGroup(texture, mask);
    beginPass(target);
    ++counts.draws;
    commands.setBindGroup(0, group);
    commands.draw(pipelines[static_cast<std::size_t>(program)], 6, 1, arguments);
}

RenderShaders::GeometryArguments Renderer::describeGeometry(const Rml::Vector2f translation) const {
    return {.transform = {transform[0], transform[1], transform[2], transform[3]}, .translation = {translation.x + shift.x, translation.y + shift.y}};
}

void Renderer::drawGeometry(const Program program, const Rml::CompiledGeometryHandle handle, const NoorRHI::BindGroup& group,
                            RenderShaders::GeometryArguments arguments) {
    const Geometry& geometry = geometries.get(handle);
    if (geometry.indexCount == 0)
        return;
    beginPass(layers[layerCount - 1]);
    arguments.vertices = geometry.vertices.getPtr().as<RenderShaders::Vertex>();
    ++counts.draws;
    commands.setBindGroup(0, group);
    commands.draw(pipelines[static_cast<std::size_t>(program)], geometry.indices.getPtr().as<std::uint32_t>(), geometry.indexCount, 1, arguments);
}

Rml::CompiledGeometryHandle Renderer::CompileGeometry(const Rml::Span<const Rml::Vertex> vertices, const Rml::Span<const int> indices) {
    Geometry geometry;
    if (vertices.empty() || indices.empty())
        return geometries.add(std::move(geometry));
    if (auto opened = geometry.vertices.open(device, vertices.size()); !opened)
        fatal("The renderer cannot open a vertex buffer", opened.error());
    if (auto opened = geometry.indices.open(device, indices.size()); !opened)
        fatal("The renderer cannot open an index buffer", opened.error());
    if (auto uploaded = geometry.vertices.upload({vertices.data(), vertices.size()}); !uploaded)
        fatal("The renderer cannot upload vertices", uploaded.error());
    if (auto uploaded = geometry.indices.upload({indices.data(), indices.size()}); !uploaded)
        fatal("The renderer cannot upload indices", uploaded.error());
    geometry.indexCount = static_cast<std::uint32_t>(indices.size());
    ++counts.geometryUploads;
    counts.uploadedBytes += vertices.size() * sizeof(Rml::Vertex) + indices.size() * sizeof(int);
    return geometries.add(std::move(geometry));
}

void Renderer::RenderGeometry(const Rml::CompiledGeometryHandle geometry, const Rml::Vector2f translation, const Rml::TextureHandle texture) {
    RenderShaders::GeometryArguments arguments = describeGeometry(translation);
    if (!texture)
        return drawGeometry(clipped(Program::Color), geometry, textures.get(placeholder).group, arguments);
    const Texture& sampled = textures.get(texture);
    arguments.textureMode = static_cast<std::uint32_t>(sampled.mode);
    arguments.snap = snapped ? 1u : 0u;
    drawGeometry(clipped(Program::Texture), geometry, sampled.group, arguments);
}

void Renderer::ReleaseGeometry(const Rml::CompiledGeometryHandle geometry) {
    geometries.remove(geometry);
}

RenderCounts Renderer::takeCounts() {
    RenderCounts taken = std::exchange(counts, {});
    taken.liveGeometries = geometries.size();
    taken.liveTextures = textures.size();
    return taken;
}

void Renderer::setTimed(const bool timed) {
    this->timed = timed;
    if (timed)
        return;
    timestamps = {};
    timestampIndex = 0;
    gpuMilliseconds = 0.0;
}

void Renderer::setExternalTextureReader(const std::string_view prefix, ExternalTextureReader* const reader) {
    this->prefix = prefix;
    this->reader = reader;
}

void Renderer::addExternalTexture(const Rml::String& key, const Rml::TextureHandle handle, const Rml::Vector2i dimensions) {
    if (dimensions.x <= 0 || dimensions.y <= 0)
        fatal("an external texture has a positive width and height");
    const Rml::String source = sourceOf(key);
    if (!readingSources.erase(source))
        fatal(std::format("The external texture '{}' was added without a read in flight.", key));
    const auto [found, added] = uploadedTextures.try_emplace(key, UploadedTexture{handle, dimensions});
    if (!added)
        fatal(std::format("The external texture '{}' was added twice before RmlUi loaded it.", key));
    if (Rml::ReleaseTexture(source, this)) {
        arrivedSources.insert(source);
        return;
    }
    uploadedTextures.erase(found);
    textures.remove(handle);
}

void Renderer::failExternalTexture(const Rml::String& key) {
    if (!readingSources.erase(sourceOf(key)))
        fatal(std::format("The external texture '{}' failed without a read in flight.", key));
}

void Renderer::reloadExternalTextures() {
    readingSources.clear();
    for (const auto& [key, texture] : uploadedTextures)
        textures.remove(texture.handle);
    uploadedTextures.clear();
    for (const Rml::String& key : loadedKeys)
        Rml::ReleaseTexture(sourceOf(key), this);
}

Rml::TextureHandle Renderer::LoadTexture(Rml::Vector2i& textureDimensions, const Rml::String& source) {
    if (!reader || !source.starts_with(prefix))
        return loadImageFile(textureDimensions, source);

    const Rml::String key = source.substr(prefix.size());
    loadedKeys.insert(key);
    const auto uploaded = uploadedTextures.find(key);
    if (uploaded == uploadedTextures.end()) {
        if (readingSources.insert(source).second)
            reader->read(key);
        textureDimensions = {1, 1};
        return placeholder;
    }
    const UploadedTexture texture = uploaded->second;
    uploadedTextures.erase(uploaded);
    textureDimensions = texture.dimensions;
    return texture.handle;
}

Rml::TextureHandle Renderer::loadImageFile(Rml::Vector2i& textureDimensions, const Rml::String& source) {
    Rml::String file;
    if (!Rml::GetFileInterface()->LoadFile(source, file)) {
        Rml::Log::Message(Rml::Log::LT_ERROR, "The image '%s' could not be read.", source.c_str());
        return {};
    }
    const std::optional<DecodedImage> image = decodeImage(file);
    if (!image) {
        Rml::Log::Message(Rml::Log::LT_ERROR, "The image '%s' is not a PNG or JPEG file.", source.c_str());
        return {};
    }
    textureDimensions = image->dimensions;
    return GenerateTexture(image->pixels, textureDimensions);
}

Rml::TextureHandle Renderer::GenerateTexture(const Rml::Span<const Rml::byte> source, const Rml::Vector2i sourceDimensions) {
    NoorRHI::Image image = openImage(sourceDimensions, getTextureFormat(colorFormat), NoorRHI::ImageUsage::Sampled, 1);
    if (auto uploaded = image.upload(std::as_bytes(std::span(source.data(), source.size()))); !uploaded)
        fatal("The renderer cannot upload a texture", uploaded.error());
    return addTexture(std::move(image), TextureMode::Premultiplied);
}

void Renderer::ReleaseTexture(const Rml::TextureHandle texture) {
    if (texture == placeholder)
        return;
    textures.remove(texture);
}

void Renderer::EnableScissorRegion(const bool enable) {
    if (!enable)
        setScissor(std::nullopt);
}

void Renderer::SetScissorRegion(const Rml::Rectanglei region) {
    setScissor(region.Translate(origin));
}

void Renderer::EnableClipMask(const bool enable) {
    clipMask = enable;
}

void Renderer::fillStencil(const std::uint32_t value) {
    setStencilReference(value);
    draw(layers[layerCount - 1], Program::StencilFill, textures.get(placeholder).image, fullscreen());
}

void Renderer::RenderToClipMask(const Rml::ClipMaskOperation operation, const Rml::CompiledGeometryHandle geometry, const Rml::Vector2f translation) {
    //! RmlUi keeps a mask while the scissor changes, so the mask covers the target and not only the scissor.
    const std::optional<Rml::Rectanglei> region = scissor;
    setScissor(std::nullopt);
    switch (operation) {
    case Rml::ClipMaskOperation::Set:
        fillStencil(0);
        setStencilReference(1);
        drawGeometry(Program::MaskReplace, geometry, textures.get(placeholder).group, describeGeometry(translation));
        stencilTest = 1;
        break;
    case Rml::ClipMaskOperation::SetInverse:
        fillStencil(1);
        setStencilReference(0);
        drawGeometry(Program::MaskReplace, geometry, textures.get(placeholder).group, describeGeometry(translation));
        stencilTest = 1;
        break;
    case Rml::ClipMaskOperation::Intersect:
        drawGeometry(Program::MaskIncrement, geometry, textures.get(placeholder).group, describeGeometry(translation));
        stencilTest += 1;
        break;
    }
    setStencilReference(stencilTest);
    setScissor(region);
}

void Renderer::SetTransform(const Rml::Matrix4f* const newTransform) {
    shift = {};
    snapped = true;
    if (!newTransform) {
        transform = toRows(projection);
        return;
    }
    const Rml::Vector4f moved = *newTransform * Rml::Vector4f(0.0f, 0.0f, 0.0f, 1.0f);
    if (*newTransform == Rml::Matrix4f::Translate(moved.x, moved.y, 0.0f)) {
        shift = {moved.x, moved.y};
        transform = toRows(projection);
        return;
    }
    snapped = false;
    transform = toRows(projection * *newTransform);
}

Rml::LayerHandle Renderer::PushLayer() {
    ++counts.layers;
    beginPass(acquireLayer(), true);
    return layerCount - 1;
}

const NoorRHI::Image& Renderer::acquireLayer() {
    if (layerCount == layers.size()) {
        //! A layer of one sample is drawn from in place of a resolve.
        const NoorRHI::ImageUsage usage =
            layerSamples > 1 ? NoorRHI::ImageUsage::ColorAttachment : NoorRHI::ImageUsage::ColorAttachment | NoorRHI::ImageUsage::Sampled;
        layers.push_back(openImage(viewport, colorFormat, usage, layerSamples));
        layerUses.emplace_back();
    }
    layerUses[layerCount] = std::chrono::steady_clock::now();
    return layers[layerCount++];
}

void Renderer::CompositeLayers(const Rml::LayerHandle source, const Rml::LayerHandle destination, const Rml::BlendMode blendMode,
                               const Rml::Span<const Rml::CompiledFilterHandle> filterHandles) {
    const Program program = blendMode == Rml::BlendMode::Replace ? Program::CompositeReplace : Program::Composite;
    //! A layer of one sample with no filters is drawn from in place, so it needs no copy.
    if (layerSamples == 1 && source != 0 && filterHandles.empty())
        return draw(layers[destination], clipped(program), layers[source], fullscreen());
    resolve(source, getScissorOrViewport());
    renderFilters(filterHandles);
    draw(layers[destination], clipped(program), getPostprocess(0), fullscreen());
}

void Renderer::PopLayer() {
    --layerCount;
}

Rml::TextureHandle Renderer::SaveLayerAsTexture() {
    const Rml::Rectanglei bounds = getScissorOrViewport().IntersectIfValid(Rml::Rectanglei::FromSize(viewport));
    if (!bounds.Valid() || bounds.Width() == 0 || bounds.Height() == 0) {
        Rml::Log::Message(Rml::Log::LT_ERROR, "The layer has no area to save as a texture.");
        return {};
    }
    NoorRHI::Image image = openImage(bounds.Size(), colorFormat, NoorRHI::ImageUsage::Sampled, 1);
    resolve(layerCount - 1, bounds);
    commands.copy(getPostprocess(0), image, {.region = toRect(bounds)});
    return addTexture(std::move(image), TextureMode::Premultiplied);
}

Rml::CompiledFilterHandle Renderer::SaveLayerAsMaskImage() {
    resolve(layerCount - 1, getScissorOrViewport());
    draw(getBlendMask(), Program::Copy, getPostprocess(0), fullscreen());
    return filters.add({.type = FilterType::MaskImage});
}

Rml::CompiledFilterHandle Renderer::CompileFilter(const Rml::String& name, const Rml::Dictionary& parameters) {
    Filter filter;
    Rml::Matrix4f matrix = Rml::Matrix4f::Identity();
    if (name == "opacity") {
        filter.type = FilterType::Opacity;
        filter.value = Rml::Get(parameters, "value", 1.0f);
        return filters.add(filter);
    }
    if (name == "blur") {
        filter.type = FilterType::Blur;
        filter.value = Rml::Get(parameters, "sigma", 1.0f);
        return filters.add(filter);
    }
    if (name == "drop-shadow") {
        filter.type = FilterType::DropShadow;
        filter.value = Rml::Get(parameters, "sigma", 0.0f);
        filter.color = toFloat4(Rml::Get(parameters, "color", Rml::Colourb()).ToPremultiplied());
        filter.offset = Rml::Get(parameters, "offset", Rml::Vector2f(0.0f));
        return filters.add(filter);
    }
    if (name == "brightness") {
        const float value = Rml::Get(parameters, "value", 1.0f);
        matrix = Rml::Matrix4f::Diag(value, value, value, 1.0f);
    } else if (name == "contrast") {
        const float value = Rml::Get(parameters, "value", 1.0f);
        const float grayness = 0.5f - 0.5f * value;
        matrix = Rml::Matrix4f::Diag(value, value, value, 1.0f);
        matrix.SetColumn(3, Rml::Vector4f(grayness, grayness, grayness, 1.0f));
    } else if (name == "invert") {
        const float value = std::clamp(Rml::Get(parameters, "value", 1.0f), 0.0f, 1.0f);
        const float inverted = 1.0f - 2.0f * value;
        matrix = Rml::Matrix4f::Diag(inverted, inverted, inverted, 1.0f);
        matrix.SetColumn(3, Rml::Vector4f(value, value, value, 1.0f));
    } else if (name == "grayscale") {
        const float value = Rml::Get(parameters, "value", 1.0f);
        const float reverse = 1.0f - value;
        const Rml::Vector3f gray = value * Rml::Vector3f(0.2126f, 0.7152f, 0.0722f);
        matrix = Rml::Matrix4f::FromRows({gray.x + reverse, gray.y, gray.z, 0.0f}, {gray.x, gray.y + reverse, gray.z, 0.0f},
                                         {gray.x, gray.y, gray.z + reverse, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f});
    } else if (name == "sepia") {
        const float value = Rml::Get(parameters, "value", 1.0f);
        const float reverse = 1.0f - value;
        const Rml::Vector3f red = value * Rml::Vector3f(0.393f, 0.769f, 0.189f);
        const Rml::Vector3f green = value * Rml::Vector3f(0.349f, 0.686f, 0.168f);
        const Rml::Vector3f blue = value * Rml::Vector3f(0.272f, 0.534f, 0.131f);
        matrix = Rml::Matrix4f::FromRows({red.x + reverse, red.y, red.z, 0.0f}, {green.x, green.y + reverse, green.z, 0.0f},
                                         {blue.x, blue.y, blue.z + reverse, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f});
    } else if (name == "hue-rotate") {
        const float value = Rml::Get(parameters, "value", 1.0f);
        const float s = std::sin(value);
        const float c = std::cos(value);
        matrix = Rml::Matrix4f::FromRows({0.213f + 0.787f * c - 0.213f * s, 0.715f - 0.715f * c - 0.715f * s, 0.072f - 0.072f * c + 0.928f * s, 0.0f},
                                         {0.213f - 0.213f * c + 0.143f * s, 0.715f + 0.285f * c + 0.140f * s, 0.072f - 0.072f * c - 0.283f * s, 0.0f},
                                         {0.213f - 0.213f * c - 0.787f * s, 0.715f - 0.715f * c + 0.715f * s, 0.072f + 0.928f * c + 0.072f * s, 0.0f},
                                         {0.0f, 0.0f, 0.0f, 1.0f});
    } else if (name == "saturate") {
        const float value = Rml::Get(parameters, "value", 1.0f);
        matrix = Rml::Matrix4f::FromRows({0.213f + 0.787f * value, 0.715f - 0.715f * value, 0.072f - 0.072f * value, 0.0f},
                                         {0.213f - 0.213f * value, 0.715f + 0.285f * value, 0.072f - 0.072f * value, 0.0f},
                                         {0.213f - 0.213f * value, 0.715f - 0.715f * value, 0.072f + 0.928f * value, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f});
    } else {
        Rml::Log::Message(Rml::Log::LT_WARNING, "Unsupported filter type '%s'.", name.c_str());
        return {};
    }
    filter.type = FilterType::ColorMatrix;
    filter.colorMatrix = toRows(matrix);
    return filters.add(filter);
}

void Renderer::ReleaseFilter(const Rml::CompiledFilterHandle filter) {
    filters.remove(filter);
}

Rml::CompiledShaderHandle Renderer::CompileShader(const Rml::String& name, const Rml::Dictionary& parameters) {
    Gradient gradient;
    const bool repeating = Rml::Get(parameters, "repeating", false);
    if (name == "linear-gradient") {
        gradient.function = repeating ? RenderShaders::repeatingLinearGradient : RenderShaders::linearGradient;
        gradient.start = Rml::Get(parameters, "p0", Rml::Vector2f(0.0f));
        gradient.vector = Rml::Get(parameters, "p1", Rml::Vector2f(0.0f)) - gradient.start;
    } else if (name == "radial-gradient") {
        gradient.function = repeating ? RenderShaders::repeatingRadialGradient : RenderShaders::radialGradient;
        gradient.start = Rml::Get(parameters, "center", Rml::Vector2f(0.0f));
        gradient.vector = Rml::Vector2f(1.0f) / Rml::Get(parameters, "radius", Rml::Vector2f(1.0f));
    } else if (name == "conic-gradient") {
        gradient.function = repeating ? RenderShaders::repeatingConicGradient : RenderShaders::conicGradient;
        gradient.start = Rml::Get(parameters, "center", Rml::Vector2f(0.0f));
        const float angle = Rml::Get(parameters, "angle", 0.0f);
        gradient.vector = {std::cos(angle), std::sin(angle)};
    } else {
        Rml::Log::Message(Rml::Log::LT_WARNING, "Unsupported shader type '%s'.", name.c_str());
        return {};
    }

    const auto found = parameters.find("color_stop_list");
    if (found == parameters.end() || found->second.GetType() != Rml::Variant::COLORSTOPLIST) {
        Rml::Log::Message(Rml::Log::LT_WARNING, "The shader '%s' has no color stops.", name.c_str());
        return {};
    }
    const Rml::ColorStopList& stops = found->second.GetReference<Rml::ColorStopList>();
    if (stops.empty()) {
        Rml::Log::Message(Rml::Log::LT_WARNING, "The shader '%s' has no color stops.", name.c_str());
        return {};
    }
    std::vector<NoorRHI::float4> colors;
    std::vector<float> positions;
    colors.reserve(stops.size());
    positions.reserve(stops.size());
    for (const Rml::ColorStop& stop : stops) {
        colors.push_back(toFloat4(stop.color));
        positions.push_back(stop.position.number);
    }
    if (auto opened = gradient.colors.open(device, colors.size()); !opened)
        fatal("The renderer cannot open a gradient buffer", opened.error());
    if (auto opened = gradient.positions.open(device, positions.size()); !opened)
        fatal("The renderer cannot open a gradient buffer", opened.error());
    if (auto uploaded = gradient.colors.upload(colors); !uploaded)
        fatal("The renderer cannot upload a gradient", uploaded.error());
    if (auto uploaded = gradient.positions.upload(positions); !uploaded)
        fatal("The renderer cannot upload a gradient", uploaded.error());
    gradient.stopCount = static_cast<std::uint32_t>(stops.size());
    return gradients.add(std::move(gradient));
}

void Renderer::RenderShader(const Rml::CompiledShaderHandle shader, const Rml::CompiledGeometryHandle geometry, const Rml::Vector2f translation,
                            const Rml::TextureHandle) {
    const Gradient& gradient = gradients.get(shader);
    RenderShaders::GeometryArguments arguments = describeGeometry(translation);
    arguments.stopColors = gradient.colors.getPtr();
    arguments.stopPositions = gradient.positions.getPtr();
    arguments.gradientStart = {gradient.start.x, gradient.start.y};
    arguments.gradientVector = {gradient.vector.x, gradient.vector.y};
    arguments.gradientFunction = gradient.function;
    arguments.stopCount = gradient.stopCount;
    drawGeometry(clipped(Program::Gradient), geometry, textures.get(placeholder).group, arguments);
}

void Renderer::ReleaseShader(const Rml::CompiledShaderHandle shader) {
    gradients.remove(shader);
}

void Renderer::renderFilters(const Rml::Span<const Rml::CompiledFilterHandle> filterHandles) {
    for (const Rml::CompiledFilterHandle handle : filterHandles) {
        const Filter& filter = filters.get(handle);
        RenderShaders::PassArguments arguments = fullscreen();
        switch (filter.type) {
        case FilterType::Opacity:
            arguments.opacity = filter.value;
            draw(getPostprocess(1), Program::Copy, getPostprocess(0), arguments);
            swapPostprocess();
            break;
        case FilterType::Blur:
            blur(filter.value, getPostprocess(0), getPostprocess(1), getScissorOrViewport());
            break;
        case FilterType::DropShadow: {
            const Rml::Rectanglei window = getScissorOrViewport();
            const Rml::Vector2f offset = filter.offset / Rml::Vector2f(viewport);
            arguments.source = {-offset.x, -offset.y, 1.0f - offset.x, 1.0f - offset.y};
            arguments.limits = toLimits(window);
            arguments.color = filter.color;
            draw(getPostprocess(1), Program::DropShadow, getPostprocess(0), arguments);
            if (filter.value >= 0.5f)
                blur(filter.value, getPostprocess(1), getPostprocess(2), window);
            draw(getPostprocess(1), Program::CopyBlended, getPostprocess(0), fullscreen());
            swapPostprocess();
            break;
        }
        case FilterType::ColorMatrix:
            arguments.colorMatrix[0] = filter.colorMatrix[0];
            arguments.colorMatrix[1] = filter.colorMatrix[1];
            arguments.colorMatrix[2] = filter.colorMatrix[2];
            arguments.colorMatrix[3] = filter.colorMatrix[3];
            draw(getPostprocess(1), Program::ColorMatrix, getPostprocess(0), arguments);
            swapPostprocess();
            break;
        case FilterType::MaskImage:
            draw(getPostprocess(1), Program::BlendMask, getPostprocess(0), getBlendMask(), arguments);
            swapPostprocess();
            break;
        }
    }
}

void Renderer::blur(const float desiredSigma, const NoorRHI::Image& sourceDestination, const NoorRHI::Image& temporary, const Rml::Rectanglei window) {
    int passLevel = 0;
    float sigma = 0.0f;
    sigmaToParameters(desiredSigma, passLevel, sigma);
    const std::optional<Rml::Rectanglei> originalScissor = scissor;

    Rml::Rectanglei region = window;
    setScissor(region);
    const Rml::Rectanglei half = Rml::Rectanglei::FromSize(viewport / 2);
    const Rml::Vector2f uvScaling = {viewport.x % 2 == 1 ? 1.0f - 1.0f / static_cast<float>(viewport.x) : 1.0f,
                                     viewport.y % 2 == 1 ? 1.0f - 1.0f / static_cast<float>(viewport.y) : 1.0f};
    for (int level = 0; level < passLevel; ++level) {
        region.p0 = (region.p0 + Rml::Vector2i(1)) / 2;
        region.p1 = Rml::Math::Max(region.p1 / 2, region.p0);
        const bool fromSource = level % 2 == 0;
        RenderShaders::PassArguments arguments = fullscreen();
        arguments.target = toClipRect(half);
        arguments.source = {0.0f, 0.0f, uvScaling.x, uvScaling.y};
        setScissor(region);
        draw(fromSource ? temporary : sourceDestination, Program::Copy, fromSource ? sourceDestination : temporary, arguments);
    }
    if (passLevel % 2 == 0)
        draw(temporary, Program::Copy, sourceDestination, fullscreen());

    RenderShaders::PassArguments arguments = fullscreen();
    arguments.weights = blurWeights(sigma);
    arguments.limits = toLimits(region);
    arguments.texelOffset = {0.0f, 1.0f / static_cast<float>(viewport.y)};
    draw(sourceDestination, Program::Blur, temporary, arguments);

    setScissor(region.Extend(1));
    draw(temporary, Program::Clear, sourceDestination, arguments);
    setScissor(region);
    arguments.texelOffset = {1.0f / static_cast<float>(viewport.x), 0.0f};
    draw(temporary, Program::Blur, sourceDestination, arguments);

    setScissor(window);
    RenderShaders::PassArguments upscale = fullscreen();
    upscale.source = toUvRect(region);
    upscale.target = toClipRect(window);
    draw(sourceDestination, Program::Copy, temporary, upscale);
    const Rml::Rectanglei aligned = Rml::Rectanglei::FromCorners(region.p0 * (1 << passLevel), region.p1 * (1 << passLevel));
    if (aligned != window) {
        upscale.target = toClipRect(aligned);
        draw(sourceDestination, Program::Copy, temporary, upscale);
    }
    setScissor(originalScissor);
}

}
