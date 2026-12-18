#pragma once

#include "../Common.h"

// The sizes and knobs of a physically based bloom (Jimenez, "Next Generation
// Post Processing in Call of Duty: Advanced Warfare", 2014): the HDR scene is
// downsampled through a chain of half-size levels with a 13-tap filter, then
// tent-filtered back up the chain, each level adding to the one above, and the
// result is added to the scene before the tone curve. Bloom draws it; this
// is the arithmetic, which needs no GPU.
namespace BlenderSupport::Blocks
{
struct BloomSettings final
{
    bool operator==(const BloomSettings&) const = default;

    // Off draws nothing and costs nothing.
    bool enabled = false;

    // How much of the blurred image is added to the scene: 0 none, 1 the
    // whole glow. Adding never darkens, so this only sets how strong it is.
    float intensity = 0.5f;

    // The upsample tent's reach, in texels of the level it reads: 1 is the
    // filter as published, larger spreads each level's glow further.
    float radius = 1.f;

    // Half-size levels below the scene, clamped to what the size allows
    // (getBloomChainSizes); each one doubles the glow's reach.
    int mipCount = 6;

    // The linear HDR level (of a colour's brightest channel, before exposure)
    // below which nothing blooms, with a soft knee of threshold * softKnee
    // either side of it: 1 lets only what is brighter than white glow, and
    // leaves the dim scene as it was. 0 blooms everything, as the physically
    // based bloom does.
    float threshold = 1.f;
    float softKnee = 0.5f;
};

struct BloomLevelSize final
{
    bool operator==(const BloomLevelSize&) const = default;

    int width = 0;
    int height = 0;
};

inline constexpr int maxBloomMipCount = 16;

// The levels a source of width x height downsamples into: the first half its
// size, each after it half the one before (rounded down, never below 1), as
// many as mipCount asks for (at least 1, at most maxBloomMipCount) but none
// past the first 1 x 1. Empty for an empty source.
Vector<BloomLevelSize> getBloomChainSizes(int width, int height, int mipCount);

// The soft knee threshold as the first downsample applies it: x the
// threshold, y threshold - knee, z twice the knee, w 0.25 / knee. All zero
// when the threshold is, which turns it off.
Vec4 getBloomThresholdCurve(float threshold, float softKnee);

// The CPU reference of that curve: what is left of a linear colour after it.
Vec3 applyBloomThreshold(const Vec3& colour, float threshold, float softKnee);
} // namespace BlenderSupport::Blocks
