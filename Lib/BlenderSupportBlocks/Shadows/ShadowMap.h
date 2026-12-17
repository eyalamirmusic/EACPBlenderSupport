#pragma once

#include "ShadowFitting.h"
#include "ShadowTargets.h"

#include <optional>
#include <string_view>

namespace BlenderSupport::Blocks
{
// How many depth comparisons a receiver averages. Each is a hardware 2x2
// comparison, so even Single is softened; the others spread their taps over
// ShadowMapSettings::filterRadiusTexels. Off skips the lookup (and the
// caster pass, for a game that checks ShadowMap::isEnabled).
enum class ShadowFilter
{
    Off = 0,
    Single = 1,
    Taps4 = 4,
    Taps9 = 9,
    Taps16 = 16
};

// Everything here is a runtime setting a quality governor may change between
// frames. The map's size and the casters' bias rebuild the target or the
// caster pipeline on the next use; the filter is the blocksShadowFilter
// override of each program that samples the map (ShadowReceiver.h).
struct ShadowMapSettings final
{
    bool operator==(const ShadowMapSettings&) const = default;

    int size = 2048;
    ShadowFilter filter = ShadowFilter::Taps16;

    // The square the map covers around its focus, and how deep it is.
    float halfExtent = 14.f;
    float depthRange = 60.f;
    bool snapToTexels = true;

    // In map texels: how far the filter's taps spread, and how far a receiver
    // is pushed along its normal before the lookup.
    float filterRadiusTexels = 3.f;
    float normalOffsetTexels = 1.5f;

    // The casters' polygon offset (RenderPipelineDescriptor::depthBias).
    float depthBiasConstant = 2.f;
    float depthBiasSlope = 2.5f;
};

// A directional light's single orthographic shadow map: a depth target that
// any instanced batch can be drawn into (ShadowCasters), fitted around a
// focus each frame, and sampled by the game's own shaders
// (ShadowReceiverUniforms, sampleShadow). For a view that reaches further
// than one map covers well, CascadedShadowMap splits it into cascades.
class ShadowMap final
{
public:
    explicit ShadowMap(const ShadowMapSettings& settingsToUse = {});

    void setSettings(const ShadowMapSettings& settingsToUse);
    const ShadowMapSettings& getSettings() const { return settings; }

    bool isEnabled() const { return settings.filter != ShadowFilter::Off; }

    void fitAround(const Vec3& towardLight, const Vec3& focus);

    // For a game that fits the map its own way.
    void setLightViewProjection(const Mat4& viewProjection, float texelWorldSize);

    const Mat4& getLightViewProjection() const { return fit.viewProjection; }
    float getTexelWorldSize() const { return fit.texelWorldSize; }

    // Made on first use: settings.size on a side while enabled, one texel
    // (never drawn, still bindable) while off.
    const GPU::Texture& getTarget();

    // Clears the depth plane and opens the pass casters draw into.
    GPU::RenderPass beginCasterPass(GPU::Frame& frame,
                                    std::string_view label = "shadow map");

    // What a caster program is prepared with: depth only, no culling, the
    // settings' bias.
    GPU::RenderPipelineDescriptor makeCasterPipeline() const;

    // Bumped whenever the target or the caster pipeline changes, so a caster
    // knows to prepare again.
    int getGeneration() const { return generation; }

private:
    int targetSize() const;

    ShadowMapSettings settings;
    OrthographicShadowFit fit;
    std::optional<GPU::Texture> target;
    int generation = 0;
};
} // namespace BlenderSupport::Blocks
