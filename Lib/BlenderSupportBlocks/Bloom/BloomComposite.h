#pragma once

#include "../Shading/ToneCurve.h"
#include "BloomPrograms.h"

// Adding Bloom's result to the HDR scene, before the tone curve, from a
// game's own present or tonemap program:
//
//   BloomCompositeUniforms bloom;                     // a program member
//   bloom.visit(visitor);                             // in reflectMembers
//   auto glowing = composeBloom(bloom, hdr, fragmentCoordinate()); // define()
//   bloomPass.setComposite(bloom, settings.intensity); // each frame
//
// or BloomCompositeProgram, which is that and the tone curve.
namespace BlenderSupport::Blocks
{
// Header-only, as the shader tool builds the programs that hold one without
// linking this library.
struct BloomCompositeUniforms final
{
    BloomCompositeUniforms()
    {
        image.sampling = GPU::TextureSampling {GPU::TextureFilter::Linear,
                                               GPU::TextureAddressMode::Clamp};
    }

    void visit(GPU::ShaderVisitor& visitor)
    {
        visitor("blocksBloomImage", image);
        visitor("blocksBloomParameters", parameters);
    }

    GPU::Uniform<GPU::Texture2D> image;
    // x: the intensity, y: the scale that averages the levels' sum, zw: a
    // texel of the target composed into, in uv.
    GPU::Uniform<GPU::Float4> parameters;
};

// The scene with the bloom added on top, scaled by the intensity, at the
// target pixel fragmentCoordinate names (the program's fragmentCoordinate()):
// scene + bloom * scale * intensity, so it only ever brightens.
GPU::Float3 composeBloom(BloomCompositeUniforms& bloom,
                         const GPU::Float3& scene,
                         const GPU::Float4& fragmentCoordinate);

// Reads an HDR scene texture (a resolved render target) at the pixel it
// draws, adds Bloom's result, scales by the exposure and maps through the
// blocksToneCurve override (KhronosNeutral unless set): a game's present pass
// with bloom, drawn into the drawable or, with ToneCurve::None, into an HDR
// target its own tone mapping reads.
struct BloomCompositeProgram final : ComposedProgram
{
    BloomCompositeProgram();

    void reflectMembers(GPU::ShaderVisitor& visitor) override
    {
        bloom.visit(visitor);
        EACP_GPU_FIELDS(visitor, sceneImage, exposure)
    }

    void define() override;

    // Draws the triangle covering the target.
    void draw(GPU::RenderPass& pass);

    BloomCompositeUniforms bloom;
    GPU::Uniform<GPU::Texture2D> sceneImage;
    GPU::Uniform<GPU::Float> exposure;
};
} // namespace BlenderSupport::Blocks
