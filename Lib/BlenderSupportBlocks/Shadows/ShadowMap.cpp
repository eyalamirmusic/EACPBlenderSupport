#include "ShadowMap.h"

#include <algorithm>

namespace BlenderSupport::Blocks
{
namespace
{
constexpr auto targetColourFormat = GPU::TextureFormat::R8Unorm;

GPU::Texture makeShadowTarget(int size)
{
    auto descriptor = GPU::TextureDescriptor {};
    descriptor.width = size;
    descriptor.height = size;
    descriptor.format = targetColourFormat;
    descriptor.renderTarget = true;
    descriptor.depth = true;
    descriptor.sampleableDepth = true;
    return GPU::Device::shared().makeTexture(descriptor, nullptr);
}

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
        target = makeShadowTarget(targetSize());

    return *target;
}

GPU::RenderPass ShadowMap::beginCasterPass(GPU::Frame& frame, std::string_view label)
{
    auto descriptor = GPU::RenderPassDescriptor {};
    descriptor.clearDepth = 1.f;
    descriptor.depthAction = GPU::DepthAction::Keep;
    descriptor.label = label;
    return frame.beginPass(getTarget(), descriptor);
}

GPU::RenderPipelineDescriptor ShadowMap::makeCasterPipeline() const
{
    auto descriptor = GPU::RenderPipelineDescriptor {};
    descriptor.colorFormat = GPU::pixelFormatFor(targetColourFormat);
    descriptor.sampleCount = 1;
    descriptor.cullMode = GPU::CullMode::None;
    descriptor.depth = true;
    descriptor.depthCompare = GPU::DepthCompare::LessEqual;
    descriptor.depthWrite = true;
    descriptor.depthBias = {.constant = settings.depthBiasConstant,
                            .slopeScale = settings.depthBiasSlope};
    return descriptor;
}
} // namespace BlenderSupport::Blocks
