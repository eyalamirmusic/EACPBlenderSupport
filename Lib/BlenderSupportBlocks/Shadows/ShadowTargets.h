#pragma once

#include "../Common.h"

#include <string_view>

// What every shadow map shares, whatever light it is for: a depth target
// casters draw into and receivers sample with a comparison, its caster
// pipeline and its caster pass. ShadowMap, CascadedShadowMap, SpotShadowMaps
// and PointShadowMap are made of these; a renderer that keeps maps its own
// way builds them from the same pieces.
namespace BlenderSupport::Blocks
{
struct ShadowTargetShape final
{
    bool operator==(const ShadowTargetShape&) const = default;

    int size = 1;
    GPU::TextureType kind = GPU::TextureType::TwoD;
    // The layers of a TwoDArray; a TwoD or a Cube has one.
    int layers = 1;
};

// The polygon offset casters draw with (RenderPipelineDescriptor::depthBias).
struct ShadowCasterBias final
{
    bool operator==(const ShadowCasterBias&) const = default;

    float constant = 2.f;
    float slope = 2.5f;
};

// R8 where the device renders to it, else RGBA8: the colour plane a depth
// pass needs, never read.
GPU::TextureFormat getShadowTargetColourFormat();

// A depth target that can be sampled with a comparison, with a colour plane
// of getShadowTargetColourFormat().
GPU::Texture makeShadowTarget(const ShadowTargetShape& shape);

// Depth only, no culling (a single-sided plane still casts), the bias given,
// and the colour format of makeShadowTarget's targets.
GPU::RenderPipelineDescriptor makeShadowCasterPipeline(const ShadowCasterBias& bias);

// Clears one layer (or cube face) of a target's depth to the far plane and
// opens the pass its casters draw into.
GPU::RenderPass beginShadowCasterPass(GPU::Frame& frame,
                                      const GPU::Texture& target,
                                      int layer,
                                      std::string_view label);
} // namespace BlenderSupport::Blocks
