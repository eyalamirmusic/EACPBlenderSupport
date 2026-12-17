#include "CascadedShadowMap.h"

#include <algorithm>

namespace BlenderSupport::Blocks
{
namespace
{
int clampedCascadeCount(int numCascades)
{
    return std::clamp(numCascades, 1, maxCascades);
}

bool changesTarget(const CascadedShadowMapSettings& before,
                   const CascadedShadowMapSettings& after)
{
    auto wasEnabled = before.filter != ShadowFilter::Off;
    auto isEnabled = after.filter != ShadowFilter::Off;

    if (wasEnabled != isEnabled)
        return true;

    return isEnabled
           && (before.size != after.size
               || clampedCascadeCount(before.numCascades)
                      != clampedCascadeCount(after.numCascades));
}

bool changesCasterPipeline(const CascadedShadowMapSettings& before,
                           const CascadedShadowMapSettings& after)
{
    return before.depthBiasConstant != after.depthBiasConstant
           || before.depthBiasSlope != after.depthBiasSlope;
}

float reachOf(const SceneCamera& camera, float shadowDistance)
{
    auto reach = camera.farPlane;

    if (shadowDistance > 0.f)
        reach = std::min(reach, shadowDistance);

    return std::max(reach, camera.nearPlane * 2.f);
}
} // namespace

Vector<ShadowCascadeFit> fitShadowCascades(const SceneCamera& camera,
                                           float aspectRatio,
                                           const Vec3& towardLight,
                                           const CascadedShadowMapSettings& settings)
{
    auto aspect = aspectRatio > 1e-4f ? aspectRatio : 1.f;
    auto splits = cascadeSplits(camera.nearPlane,
                                reachOf(camera, settings.shadowDistance),
                                clampedCascadeCount(settings.numCascades),
                                settings.splitBlend);
    auto band = std::clamp(settings.blendBand, 0.f, 1.f);
    auto reachTowardLight = std::max(settings.casterReach, 0.f);

    auto fits = Vector<ShadowCascadeFit> {};

    for (int index = 0; index + 1 < splits.size(); ++index)
    {
        auto nearDistance = splits[index];
        auto farDistance = splits[index + 1];
        auto sphere = cascadeSliceSphere(camera, aspect, nearDistance, farDistance);
        auto depthRange = 2.f * (sphere.radius + reachTowardLight);
        auto square = fitOrthographicShadow(towardLight,
                                            sphere.centre,
                                            sphere.radius,
                                            depthRange,
                                            settings.size,
                                            settings.snapToTexels);

        auto fit = ShadowCascadeFit {};
        fit.viewProjection = square.viewProjection;
        fit.texelWorldSize = square.texelWorldSize;
        fit.nearDistance = nearDistance;
        fit.farDistance = farDistance;
        fit.blendStartDistance = farDistance - band * (farDistance - nearDistance);
        fit.slice = {sphere.centre, sphere.radius};
        fits.add(fit);
    }

    return fits;
}

CascadedShadowMap::CascadedShadowMap(const CascadedShadowMapSettings& settingsToUse)
    : settings(settingsToUse)
{
}

void CascadedShadowMap::setSettings(const CascadedShadowMapSettings& settingsToUse)
{
    if (changesTarget(settings, settingsToUse))
    {
        target.reset();
        ++generation;
    }
    else if (changesCasterPipeline(settings, settingsToUse))
    {
        ++generation;
    }

    settings = settingsToUse;
}

void CascadedShadowMap::fitAround(const SceneCamera& camera,
                                  float aspectRatio,
                                  const Vec3& towardLight)
{
    setCascades(fitShadowCascades(camera, aspectRatio, towardLight, settings),
                camera);
}

void CascadedShadowMap::setCascades(const Vector<ShadowCascadeFit>& fits,
                                    const SceneCamera& camera)
{
    cascades = fits;

    auto forward = camera.forward();
    viewDepthAxis = {
        forward.x, forward.y, forward.z, -eacp::Maths::dot(camera.eye, forward)};
}

Frustum CascadedShadowMap::getCasterFrustum(int cascade) const
{
    return Frustum::fromViewProjection(cascades[cascade].viewProjection,
                                       FrustumPlanes::Sides);
}

int CascadedShadowMap::targetSize() const
{
    return isEnabled() ? std::max(settings.size, 1) : 1;
}

int CascadedShadowMap::targetLayers() const
{
    return isEnabled() ? clampedCascadeCount(settings.numCascades) : 1;
}

const GPU::Texture& CascadedShadowMap::getTarget()
{
    if (!target.has_value())
        target = makeShadowTarget({.size = targetSize(),
                                   .kind = GPU::TextureType::TwoDArray,
                                   .layers = targetLayers()});

    return *target;
}

GPU::RenderPass CascadedShadowMap::beginCasterPass(GPU::Frame& frame,
                                                   int cascade,
                                                   std::string_view label)
{
    return beginShadowCasterPass(
        frame, getTarget(), std::clamp(cascade, 0, targetLayers() - 1), label);
}

GPU::RenderPipelineDescriptor CascadedShadowMap::makeCasterPipeline() const
{
    return makeShadowCasterPipeline(
        {.constant = settings.depthBiasConstant, .slope = settings.depthBiasSlope});
}
} // namespace BlenderSupport::Blocks
