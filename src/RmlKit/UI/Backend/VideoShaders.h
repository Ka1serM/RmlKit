#pragma once

#include "NoorRHI/Shaders/ShaderTypes.h"

namespace VideoShaders {

using namespace NoorRHI;

struct Planes {
    Texture luma;
    Texture blueDifference;
    Texture redDifference;
    TextureSampler sampler;
};

struct Arguments {
    float4 colorMatrix[3];
    float2 size;
};

}
