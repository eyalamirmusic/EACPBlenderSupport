#pragma once

#include "../Program/ComposedProgram.h"
#include "ShadowMap.h"

#include <functional>
#include <optional>

// Sampling a ShadowMap from a game's own fragment shader:
//
//   ShadowReceiverUniforms shadow;                    // a program member
//   shadow.visit(visitor);                            // in reflectMembers
//   auto filter = declareShadowFilter(*this);         // in define()
//   auto lit = sampleShadow(*this, shadow, filter, world, normal);
//   shadow.set(shadowMap);                            // each frame
//
// The filter is the blocksShadowFilter override, so changing it for a quality
// tier specialises the pipeline (ShaderProgram::specialize) rather than
// compiling another shader.
namespace BlenderSupport::Blocks
{
inline constexpr auto shadowFilterOverrideName = "blocksShadowFilter";

inline GPU::Int
    declareShadowFilter(ComposedProgram& program,
                        ShadowFilter defaultFilter = ShadowFilter::Taps16)
{
    return program.overrideConstant<GPU::Int>(shadowFilterOverrideName,
                                              static_cast<int>(defaultFilter));
}

inline void setShadowFilter(GPU::OverrideValues& values, ShadowFilter filter)
{
    values.set(shadowFilterOverrideName, static_cast<int>(filter));
}

// Header-only, as the shader tool builds the programs that hold one without
// linking this library.
struct ShadowReceiverUniforms final
{
    ShadowReceiverUniforms()
    {
        map.sampling = GPU::TextureSampling {GPU::TextureFilter::Linear,
                                             GPU::TextureAddressMode::Clamp,
                                             GPU::TextureCompare::LessEqual};
    }

    void visit(GPU::ShaderVisitor& visitor)
    {
        visitor("blocksLightViewProjection", lightViewProjection);
        visitor("blocksShadowMap", map);
        visitor("blocksShadowParameters", parameters);
    }

    // Points the map member at the shadow map's target, which has to outlive
    // the frame's draws; call again after its settings change the target.
    void set(ShadowMap& shadowMap)
    {
        const auto& settings = shadowMap.getSettings();
        const auto& target = shadowMap.getTarget();
        auto texel = 1.f / static_cast<float>(target.width());

        lightViewProjection = shadowMap.getLightViewProjection();
        map = target;
        parameters =
            Vec4 {texel,
                  texel * settings.filterRadiusTexels,
                  shadowMap.getTexelWorldSize() * settings.normalOffsetTexels,
                  0.f};
    }

    GPU::Uniform<GPU::Float4x4> lightViewProjection;
    GPU::Uniform<GPU::TextureDepth2D> map;
    // x: a texel in uv, y: the filter's radius in uv, z: the normal offset in
    // world units.
    GPU::Uniform<GPU::Float4> parameters;
};

// The filter's taps around `uv`, each a depth comparison compareAt makes there,
// averaged: one tap for Single, the 4-, 9- or 16-tap set spread over `radius`
// (in uv) for the others, 1 for Off. Every receiver shares it, whatever its
// map's layout; only the taps the filter override names are emitted live.
GPU::Float averageShadowComparisons(
    ComposedProgram& program,
    const GPU::Int& filter,
    const GPU::Float2& uv,
    const GPU::Float& radius,
    const std::function<GPU::Float(const GPU::Float2&)>& compareAt);

// The same with the filter fixed as the program is written: only its taps
// are emitted, and the program declares no override for it.
GPU::Float averageShadowComparisons(
    ComposedProgram& program,
    ShadowFilter filter,
    const GPU::Float2& uv,
    const GPU::Float& radius,
    const std::function<GPU::Float(const GPU::Float2&)>& compareAt);

// Taps9's taps lie on a 3x3 grid this share of the radius apart, so a radius
// of spacing / nineTapSpacing spaces them `spacing` apart.
inline constexpr float nineTapSpacing = 0.66f;

// The filter a receiver averages with: the blocksShadowFilter override a
// program declared (declareShadowFilter), or one fixed as the program is
// written, which adds no variants.
class ShadowFilterChoice final
{
public:
    ShadowFilterChoice(const GPU::Int& overrideToRead)
        : overrideValue(overrideToRead)
    {
    }

    ShadowFilterChoice(ShadowFilter fixedFilter)
        : fixed(fixedFilter)
    {
    }

    bool isFixedOff() const
    {
        return !overrideValue.has_value() && fixed == ShadowFilter::Off;
    }

    // `condition`, and with the override, the override not being Off.
    GPU::Bool whereFiltered(const GPU::Bool& condition) const;

    GPU::Float average(
        ComposedProgram& program,
        const GPU::Float2& uv,
        const GPU::Float& radius,
        const std::function<GPU::Float(const GPU::Float2&)>& compareAt) const;

private:
    std::optional<GPU::Int> overrideValue;
    ShadowFilter fixed = ShadowFilter::Off;
};

// 1 where the key light reaches `world`, 0 in full shadow, 1 outside the map
// and with the filter Off. `normal` is the surface's unit normal, which the
// lookup is offset along against acne. Only the filter's own taps are read:
// the rest are branched over on the override, which the compilers fold.
GPU::Float sampleShadow(ComposedProgram& program,
                        const ShadowReceiverUniforms& shadow,
                        const GPU::Int& filter,
                        const GPU::Float3& world,
                        const GPU::Float3& normal);
} // namespace BlenderSupport::Blocks
