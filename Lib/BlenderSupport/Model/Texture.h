#pragma once

#include <eacp/Core/Maths/Vec.h>
#include <eacp/Core/Utils/Containers.h>

#include <cstdint>
#include <string>

namespace BlenderSupport
{
struct ImageData
{
    std::string name;
    int width = 0;
    int height = 0;
    eacp::Vector<std::uint8_t> rgba;
};

enum class Wrap
{
    Repeat,
    MirroredRepeat,
    ClampToEdge
};

enum class Filter
{
    Nearest,
    Linear
};

enum class MipFilter
{
    Disabled,
    Nearest,
    Linear
};

struct Sampler
{
    Wrap wrapS = Wrap::Repeat;
    Wrap wrapT = Wrap::Repeat;
    Filter minFilter = Filter::Linear;
    Filter magFilter = Filter::Linear;
    MipFilter mipFilter = MipFilter::Linear;
};

struct TextureRef
{
    int imageIndex = -1;
    int samplerIndex = -1;
};

struct TextureTransform
{
    eacp::Maths::Vec2 offset;
    float rotation = 0;
    eacp::Maths::Vec2 scale {1, 1};
};

struct TextureSlot
{
    int textureIndex = -1;
    int texCoord = 0;
    TextureTransform transform;
    bool srgb = false;
};
} // namespace BlenderSupport
