#pragma once

#include "ShadowTargets.h"

#include <BlenderSupport/Lighting/Directions.h>
#include <BlenderSupport/Shadows/ShadowMaths.h>

#include <optional>
#include <string_view>

namespace BlenderSupport::Blocks
{
// Runtime settings: the size rebuilds the target, the bias the caster
// pipeline.
struct PointShadowMapSettings final
{
    bool operator==(const PointShadowMapSettings&) const = default;

    // Each face is size texels on a side.
    int size = 512;

    float depthBiasConstant = 2.f;
    float depthBiasSlope = 2.5f;
};

// A point light's shadow map: a depth cube around the light, each of its
// cubeFaceCount faces drawn by its own caster pass (ShadowCasters) from
// pointShadowFaceViewProjection, and sampled through samplePointShadow
// (LocalShadowReceivers.h), which compares by the major axis's distance.
class PointShadowMap final
{
public:
    explicit PointShadowMap(const PointShadowMapSettings& settingsToUse = {});

    void setSettings(const PointShadowMapSettings& settingsToUse);
    const PointShadowMapSettings& getSettings() const { return settings; }

    // range from localShadowRange, or the game's own.
    void fitAround(const Vec3& lightPosition, const ShadowDepthRange& range);

    const Vec3& getLightPosition() const { return position; }
    const ShadowDepthRange& getDepthRange() const { return depthRange; }
    Mat4 getFaceViewProjection(int face) const;

    // Made on first use: a cube of settings.size on a side.
    const GPU::Texture& getTarget();

    // Clears a face's depth and opens the pass its casters draw into.
    GPU::RenderPass beginCasterPass(GPU::Frame& frame,
                                    int face,
                                    std::string_view label = "point shadow");

    GPU::RenderPipelineDescriptor makeCasterPipeline() const;

    // Bumped whenever the target or the caster pipeline changes.
    int getGeneration() const { return generation; }

private:
    PointShadowMapSettings settings;
    Vec3 position;
    ShadowDepthRange depthRange;
    std::optional<GPU::Texture> target;
    int generation = 0;
};
} // namespace BlenderSupport::Blocks
