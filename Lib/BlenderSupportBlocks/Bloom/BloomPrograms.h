#pragma once

#include "../Program/ComposedProgram.h"

// The two filters Bloom draws its chain with, each a triangle covering the
// level it renders into. Header and define()s only, for the shader tool.
namespace BlenderSupport::Blocks
{
struct BloomCornerVertex final
{
    Vec2 position;
};

inline constexpr BloomCornerVertex bloomCorners[3] = {
    {{-1.f, -1.f}}, {{3.f, -1.f}}, {{-1.f, 3.f}}};

// One level from the one above it (or the scene): Jimenez's 13 bilinear taps,
// five overlapping 2x2 boxes weighted 0.5 at the centre and 0.125 at each
// corner. With karisAverage (the first downsample) each box is weighted by
// 1 / (1 + its luminance), so a lone very bright texel cannot flicker as the
// camera moves; the soft knee threshold applies there too. Prepare it into
// an RGBA16Float target with no blending.
struct BloomDownsampleProgram final : ComposedProgram
{
    BloomDownsampleProgram();

    EACP_SHADER(source, sourceTexelSize, targetTexelSize, karisAverage, threshold)

    void define() override;

    GPU::Uniform<GPU::Texture2D> source;
    GPU::Uniform<GPU::Float2> sourceTexelSize;
    GPU::Uniform<GPU::Float2> targetTexelSize;
    // 1 on the first downsample, 0 after.
    GPU::Uniform<GPU::Float> karisAverage;
    // getBloomThresholdCurve's; zero after the first downsample.
    GPU::Uniform<GPU::Float4> threshold;
};

// One level from the one below it: a 3x3 tent of bilinear taps radius texels
// of the source apart. Prepare it into an RGBA16Float target with additive
// blending, so it adds to the level already there.
struct BloomUpsampleProgram final : ComposedProgram
{
    BloomUpsampleProgram();

    EACP_SHADER(source, sourceTexelSize, targetTexelSize, radius)

    void define() override;

    GPU::Uniform<GPU::Texture2D> source;
    GPU::Uniform<GPU::Float2> sourceTexelSize;
    GPU::Uniform<GPU::Float2> targetTexelSize;
    GPU::Uniform<GPU::Float> radius;
};
} // namespace BlenderSupport::Blocks
