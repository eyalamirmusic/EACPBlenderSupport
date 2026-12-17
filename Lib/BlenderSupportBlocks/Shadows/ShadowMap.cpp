#include "ShadowMap.h"

#include <algorithm>

namespace BlenderSupport::Blocks
{
namespace
{
bool changesTarget(const ShadowMapSettings& before, const ShadowMapSettings& after)
{
    auto wasEnabled = before.filter != ShadowFilter::Off;
    auto isEnabled = after.filter != ShadowFilter::Off;
    return wasEnabled != isEnabled || (isEnabled && before.size != after.size);
}

bool changesCasterPipeline(const ShadowMapSettings& before,
                           const ShadowMapSettings& after)
{
    return before.depthBiasConstant != after.depthBiasConstant
           || before.depthBiasSlope != after.depthBiasSlope;
}
} // namespace

ShadowMap::ShadowMap(const ShadowMapSettings& settingsToUse)
    : settings(settingsToUse)
{
}

void ShadowMap::setSettings(const ShadowMapSettings& settingsToUse)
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

void ShadowMap::fitAround(const Vec3& towardLight, const Vec3& focus)
{
    fit = fitOrthographicShadow(towardLight,
                                focus,
                                settings.halfExtent,
                                settings.depthRange,
                                targetSize(),
                                settings.snapToTexels);
}

void ShadowMap::setLightViewProjection(const Mat4& viewProjection,
                                       float texelWorldSize)
{
    fit = {viewProjection, texelWorldSize};
}

int ShadowMap::targetSize() const
{
    return isEnabled() ? std::max(settings.size, 1) : 1;
}

const GPU::Texture& ShadowMap::getTarget()
{
    if (!target.has_value())
        target = makeShadowTarget({.size = targetSize()});

    return *target;
}

GPU::RenderPass ShadowMap::beginCasterPass(GPU::Frame& frame, std::string_view label)
{
    return beginShadowCasterPass(frame, getTarget(), 0, label);
}

GPU::RenderPipelineDescriptor ShadowMap::makeCasterPipeline() const
{
    return makeShadowCasterPipeline(
        {.constant = settings.depthBiasConstant, .slope = settings.depthBiasSlope});
}
} // namespace BlenderSupport::Blocks
