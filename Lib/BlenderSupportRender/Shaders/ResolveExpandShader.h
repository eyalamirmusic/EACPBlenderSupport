#pragma once

#include "FullscreenTriangle.h"

#include <BlenderSupportBlocks/Shading/Shading.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
// Turns the resolved HDR target of a luma-weighted resolve back into
// radiance (expandAfterResolve), one texel each, into a single-sampled target
// of the same size, which the tonemap then reads as it would the HDR target
// itself.
struct ResolveExpandShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::Texture2D> resolvedImage;
    eacp::GPU::Uniform<eacp::GPU::Float> resolveWeight;

    EACP_SHADER(resolvedImage, resolveWeight)

    ResolveExpandShader()
    {
        compile();
        setVertices(fullscreenTriangle);
    }

    void define() override
    {
        using namespace eacp::GPU;

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto texel = toInt(fragmentCoordinate().xy());
        auto stored = load(resolvedImage, texel, 0).xyz();
        auto radiance = Blocks::Shading::expandAfterResolve(stored, resolveWeight);
        setFragment(float4(radiance, 1.f));
    }
};
} // namespace BlenderSupport::Render
