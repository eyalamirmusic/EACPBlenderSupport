#include "ShadowTargets.h"

#include <algorithm>
#include <span>

namespace BlenderSupport::Blocks
{
GPU::TextureFormat getShadowTargetColourFormat()
{
    auto& device = GPU::Device::shared();
    return device.supportsRenderTarget(GPU::TextureFormat::R8Unorm)
               ? GPU::TextureFormat::R8Unorm
               : GPU::TextureFormat::RGBA8Unorm;
}

GPU::Texture makeShadowTarget(const ShadowTargetShape& shape)
{
    auto descriptor = GPU::TextureDescriptor {};
    descriptor.width = std::max(shape.size, 1);
    descriptor.height = std::max(shape.size, 1);
    descriptor.format = getShadowTargetColourFormat();
    descriptor.renderTarget = true;
    descriptor.depth = true;
    descriptor.sampleableDepth = true;
    descriptor.kind = shape.kind;
    descriptor.arrayLength =
        shape.kind == GPU::TextureType::TwoDArray ? std::max(shape.layers, 1) : 1;
    return GPU::Device::shared().makeTexture(descriptor, nullptr);
}

GPU::RenderPipelineDescriptor makeShadowCasterPipeline(const ShadowCasterBias& bias)
{
    auto descriptor = GPU::RenderPipelineDescriptor {};
    descriptor.colorFormat = GPU::pixelFormatFor(getShadowTargetColourFormat());
    descriptor.sampleCount = 1;
    descriptor.cullMode = GPU::CullMode::None;
    descriptor.depth = true;
    descriptor.depthCompare = GPU::DepthCompare::LessEqual;
    descriptor.depthWrite = true;
    descriptor.depthBias = {.constant = bias.constant, .slopeScale = bias.slope};
    return descriptor;
}

GPU::RenderPass beginShadowCasterPass(GPU::Frame& frame,
                                      const GPU::Texture& target,
                                      int layer,
                                      std::string_view label)
{
    auto descriptor = GPU::RenderPassDescriptor {};
    descriptor.clearDepth = 1.f;
    descriptor.depthAction = GPU::DepthAction::Keep;
    descriptor.label = label;

    if (target.kind() == GPU::TextureType::TwoD)
        return frame.beginPass(target, descriptor);

    auto colour = GPU::ColorTarget {&target};
    colour.slice = layer;
    return frame.beginMultiTargetPass(std::span<const GPU::ColorTarget> {&colour, 1},
                                      descriptor);
}
} // namespace BlenderSupport::Blocks
