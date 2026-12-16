#pragma once

#include <eacp/Core/Utils/Containers.h>

#include <string>

namespace BlenderSupport
{
enum class Interpolation
{
    Step,
    Linear,
    CubicSpline
};

enum class AnimationPath
{
    Translation,
    Rotation,
    Scale,
    Weights
};

struct AnimationSampler
{
    Interpolation interpolation = Interpolation::Linear;
    eacp::Vector<float> times;
    int components = 0;
    // Cubic keys store incoming tangent, value and outgoing tangent in order.
    eacp::Vector<float> values;
};

struct AnimationChannel
{
    int samplerIndex = -1;
    int nodeIndex = -1;
    AnimationPath path = AnimationPath::Translation;
};

struct Animation
{
    std::string name;
    eacp::Vector<AnimationChannel> channels;
    eacp::Vector<AnimationSampler> samplers;
};
} // namespace BlenderSupport
