#pragma once

#include "../Tonemap.h"
#include "FullscreenTriangle.h"

#include <BlenderSupportBlocks/Bloom/BloomComposite.h>
#include <BlenderSupportBlocks/Shading/ToneCurve.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
// The blocks' tone curve a Tonemapper draws with. Clamp has none: it is the
// clamp and sRGB encode alone, which TonemapShader adds to ToneCurve::None.
inline Blocks::ToneCurve toneCurveFor(Tonemapper tonemapper)
{
    switch (tonemapper)
    {
        case Tonemapper::KhronosPbrNeutral:
            return Blocks::ToneCurve::KhronosNeutral;
        case Tonemapper::AcesHill:
            return Blocks::ToneCurve::Aces;
        case Tonemapper::Clamp:
            break;
    }

    return Blocks::ToneCurve::None;
}

inline eacp::Vector<Tonemapper> listAllTonemappers()
{
    return {Tonemapper::KhronosPbrNeutral, Tonemapper::AcesHill, Tonemapper::Clamp};
}

inline eacp::GPU::OverrideValues makeTonemapOverrides(Tonemapper tonemapper)
{
    auto values = eacp::GPU::OverrideValues {};
    Blocks::setToneCurve(values, toneCurveFor(tonemapper));
    return values;
}

// What the tonemap pass reads: the HDR target alone, or the HDR target with
// the blocks' Bloom result added first. Each is a shader of its own, so
// the pass without bloom samples nothing more than it did before bloom.
enum class TonemapInput
{
    Scene,
    SceneWithBloom
};

// Exposes the HDR target and maps it to the drawable through the blocks'
// tone curves, chosen by the blocksToneCurve override (makeTonemapOverrides),
// so each pipeline holds one curve.
struct TonemapShader final : Blocks::ComposedProgram
{
    eacp::GPU::Uniform<eacp::GPU::Texture2D> hdrImage;
    eacp::GPU::Uniform<eacp::GPU::Float> exposure;
    Blocks::BloomCompositeUniforms bloom;

    TonemapShader()
        : TonemapShader(TonemapInput::Scene)
    {
    }

    explicit TonemapShader(TonemapInput inputToRead)
        : input(inputToRead)
    {
        compile();
        setVertices(fullscreenTriangle);
    }

    void reflectMembers(eacp::GPU::ShaderVisitor& visitor) override
    {
        EACP_GPU_FIELDS(visitor, hdrImage, exposure)

        if (input == TonemapInput::SceneWithBloom)
            bloom.visit(visitor);
    }

    void define() override
    {
        using namespace eacp::GPU;

        auto curve =
            Blocks::declareToneCurve(*this, Blocks::ToneCurve::KhronosNeutral);

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto fragment = fragmentCoordinate();
        auto texel = toInt(fragment.xy());
        auto hdr = load(hdrImage, texel, 0).xyz();

        if (input == TonemapInput::SceneWithBloom)
            hdr = Blocks::composeBloom(bloom, hdr, fragment);

        auto exposed = max(hdr * exposure, 0.f);

        auto mapped = Blocks::applyToneCurve(curve, exposed);
        auto isClampOnly = curve == static_cast<int>(Blocks::ToneCurve::None);
        auto encoded =
            select(isClampOnly, Blocks::Shading::srgbEncode(mapped), mapped);

        setFragment(float4(encoded, 1.f));
    }

    const TonemapInput input;
};
} // namespace BlenderSupport::Render
