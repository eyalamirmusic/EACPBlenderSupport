#pragma once

#include "../Culling/Frustum.h"
#include "ShadowMap.h"

#include <BlenderSupport/Scene/SceneCamera.h>
#include <BlenderSupport/Shadows/ShadowMaths.h>

#include <optional>
#include <string_view>

namespace BlenderSupport::Blocks
{
inline constexpr auto maxCascades = maxShadowCascades;

// Runtime settings, as ShadowMapSettings's: the size and the number of
// cascades rebuild the target, the bias the caster pipeline, and the filter is
// the same blocksShadowFilter override a single map's receiver reads.
struct CascadedShadowMapSettings final
{
    bool operator==(const CascadedShadowMapSettings&) const = default;

    // Each cascade's map is size texels on a side, one layer of an array.
    int size = 2048;
    ShadowFilter filter = ShadowFilter::Taps16;
    int numCascades = maxCascades;

    // How far from the eye the last cascade reaches, never past the camera's
    // far plane; 0 or less reaches the far plane.
    float shadowDistance = 80.f;
    // 1 splits the distance logarithmically, 0 evenly (cascadeSplits).
    float splitBlend = 0.75f;
    // How far toward the light beyond its slice a cascade still takes
    // casters, in world units: a tall caster outside the slice's sphere
    // still shades it.
    float casterReach = 40.f;
    // The share of each slice, at its far end, over which a receiver fades
    // into the next cascade (or, past the last, into full light), so the
    // switch never shows as a line. 0 switches at the split.
    float blendBand = 0.1f;
    bool snapToTexels = true;

    // In texels of the receiving cascade, as ShadowMapSettings's.
    float filterRadiusTexels = 2.f;
    float normalOffsetTexels = 1.5f;

    float depthBiasConstant = 2.f;
    float depthBiasSlope = 2.5f;
};

struct ShadowCascadeFit final
{
    Mat4 viewProjection;
    // How wide one texel of this cascade is in world units.
    float texelWorldSize = 0.f;
    // The slice of the view it shadows, as distances along the view.
    float nearDistance = 0.f;
    float farDistance = 0.f;
    // Where the receivers start fading into the next cascade.
    float blendStartDistance = 0.f;
    // The sphere around the slice that the cascade's square is fitted to.
    BoundingSphere slice;
};

// The cascades of a directional light for a camera: the view split from its
// near plane to the shadow distance by BlenderSupport's cascadeSplits, and
// each slice's bounding sphere (cascadeSliceSphere, which depends only on the
// lens, so a cascade keeps its size as the camera turns) covered by an
// orthographic square through fitOrthographicShadow, snapped to whole texels
// so it does not shimmer as the camera moves. Each is deep enough for the
// sphere and casterReach toward the light.
Vector<ShadowCascadeFit>
    fitShadowCascades(const SceneCamera& camera,
                      float aspectRatio,
                      const Vec3& towardLight,
                      const CascadedShadowMapSettings& settings);

// A directional light's cascaded shadow map: one depth layer per cascade of
// a 2D array (what every backend eacp has samples with a hardware
// comparison), refitted to the camera each frame, each layer drawn by its own
// caster pass (ShadowCasters), and sampled by a game's shader through
// CascadedShadowReceiverUniforms and sampleShadow, which picks the cascade by
// the receiver's view depth.
class CascadedShadowMap final
{
public:
    explicit CascadedShadowMap(const CascadedShadowMapSettings& settingsToUse = {});

    void setSettings(const CascadedShadowMapSettings& settingsToUse);
    const CascadedShadowMapSettings& getSettings() const { return settings; }

    bool isEnabled() const { return settings.filter != ShadowFilter::Off; }

    void fitAround(const SceneCamera& camera,
                   float aspectRatio,
                   const Vec3& towardLight);

    // For a renderer that fits the cascades its own way (to a scene's
    // bounds, say): at most settings.numCascades of them, nearest first, each
    // with its slice's far distance, blend start and texel size filled in.
    // The camera gives the view depth receivers pick a cascade by.
    void setCascades(const Vector<ShadowCascadeFit>& fits,
                     const SceneCamera& camera);

    int getNumCascades() const { return cascades.size(); }
    const ShadowCascadeFit& getCascade(int cascade) const
    {
        return cascades[cascade];
    }

    // What a cascade's casters are culled with: its sides only, so a caster
    // between the light and the cascade still casts.
    Frustum getCasterFrustum(int cascade) const;

    // The camera's view axis as (forward, -dot(eye, forward)): a receiver's
    // view depth is dot(world, xyz) + w.
    const Vec4& getViewDepthAxis() const { return viewDepthAxis; }

    // Made on first use: settings.numCascades layers of settings.size on a
    // side while enabled, one layer of one texel (never drawn, still
    // bindable) while off.
    const GPU::Texture& getTarget();

    // Clears a cascade's depth layer and opens the pass its casters draw into.
    GPU::RenderPass beginCasterPass(GPU::Frame& frame,
                                    int cascade,
                                    std::string_view label = "shadow cascade");

    // What a caster program is prepared with: depth only, no culling, the
    // settings' bias. The same for every cascade.
    GPU::RenderPipelineDescriptor makeCasterPipeline() const;

    // Bumped whenever the target or the caster pipeline changes.
    int getGeneration() const { return generation; }

private:
    int targetSize() const;
    int targetLayers() const;

    CascadedShadowMapSettings settings;
    Vector<ShadowCascadeFit> cascades;
    Vec4 viewDepthAxis;
    std::optional<GPU::Texture> target;
    int generation = 0;
};
} // namespace BlenderSupport::Blocks
