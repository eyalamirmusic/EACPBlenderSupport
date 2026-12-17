#pragma once

#include "../Tonemap.h"
#include "FullscreenTriangle.h"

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

// Exposes the HDR target and maps it to the drawable through the blocks'
// tone curves, chosen by the blocksToneCurve override (makeTonemapOverrides),
// so each pipeline holds one curve.
struct TonemapShader final : Blocks::ComposedProgram
{
    eacp::GPU::Uniform<eacp::GPU::Texture2D> hdrImage;
    eacp::GPU::Uniform<eacp::GPU::Float> exposure;

    EACP_SHADER(hdrImage, exposure)

    TonemapShader()
    {
        compile();
        setVertices(fullscreenTriangle);
    }

    void define() override
    {
        using namespace eacp::GPU;

        auto curve =
            Blocks::declareToneCurve(*this, Blocks::ToneCurve::KhronosNeutral);

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto texel = toInt(fragmentCoordinate().xy());
        auto hdr = load(hdrImage, texel, 0).xyz();
        auto exposed = max(hdr * exposure, 0.f);

        auto mapped = Blocks::applyToneCurve(curve, exposed);
        auto isClampOnly = curve == static_cast<int>(Blocks::ToneCurve::None);
        auto encoded =
            select(isClampOnly, Blocks::Shading::srgbEncode(mapped), mapped);

        setFragment(float4(encoded, 1.f));
    }
};
} // namespace BlenderSupport::Render
