#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include <NoorRHI/NoorRHI.h>

#include "RmlKit/Media/VideoPlayer.h"
#include "RmlKit/UI/Backend/Renderer.h"

namespace RmlKit::UI {

class VideoConverter {
public:
    explicit VideoConverter(Renderer& renderer);
    VideoConverter(const VideoConverter&) = delete;
    VideoConverter& operator=(const VideoConverter&) = delete;

    struct Planes {
        std::array<NoorRHI::Image, 3> images;
        //! Binds the images; it opens again only when an image opens again.
        NoorRHI::BindGroup group;
    };
    Renderer& getRenderer() const { return renderer; }
    void convert(const Media::VideoImage& frame, Planes& planes, const NoorRHI::Image& target);

private:
    //! Returns true when the plane opens a new image.
    bool upload(NoorRHI::CommandList& commands, const Media::VideoImage& frame, std::size_t plane, NoorRHI::Image& image);

    Renderer& renderer;
    NoorRHI::GraphicsPipeline pipeline;
    NoorRHI::Sampler sampler;
    std::vector<std::byte> packed;
};

}
