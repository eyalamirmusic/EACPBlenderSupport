#pragma once

namespace BlenderSupport::Render
{
// Shadow maps for the lights that cast them (PunctualLight::castsShadows, as
// many as assignShadowSlots fits). Off by default, which leaves the lighting
// exactly as it is without them.
struct ShadowSettings
{
    bool enabled = false;

    // Directional cascades (1 to 4) and the size of each cascade's map.
    int cascadeCount = 4;
    int directionalMapSize = 2048;
    int spotMapSize = 1024;
    int pointMapSize = 512;

    // How far from the eye the cascades reach; 0 fits them to the scene.
    float maxDistance = 0.f;

    // 1 splits the cascades logarithmically, 0 evenly.
    float splitBlend = 0.75f;

    // The casters' polygon offset (RenderPipelineDescriptor::depthBias).
    float depthBiasConstant = 2.f;
    float depthBiasSlope = 2.5f;

    // How far a receiver is pushed along its normal before the lookup, and
    // the spacing of the 3x3 filter, both in shadow-map texels.
    float normalOffset = 1.5f;
    float filterStep = 1.f;

    bool operator==(const ShadowSettings&) const = default;
};
} // namespace BlenderSupport::Render
