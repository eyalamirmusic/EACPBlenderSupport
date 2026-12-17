#pragma once

#include "Shading.h"

namespace BlenderSupport::Blocks
{
// How linear light becomes what the drawable shows, chosen per pipeline by
// the blocksToneCurve override rather than by a C++ branch around define(),
// so every curve is one shader: one blob on Metal, Vulkan and WebGPU,
// specialised at pipeline build, and one listed variant each on D3D12.
enum class ToneCurve
{
    // Linear out, for a game that tone maps in a pass of its own.
    None = 0,
    // Cows In Love's look: a soft shoulder from 0.8, then gamma 2.2.
    SoftShoulderGamma = 1,
    // Khronos PBR Neutral, then sRGB: what blender-support-render shows.
    KhronosNeutral = 2,
    // Hill's ACES fit, then sRGB.
    Aces = 3
};

inline constexpr auto toneCurveOverrideName = "blocksToneCurve";

// Declares the override in define(); its default is what a pipeline prepared
// without values shows.
inline GPU::Int
    declareToneCurve(ComposedProgram& program,
                     ToneCurve defaultCurve = ToneCurve::SoftShoulderGamma)
{
    return program.overrideConstant<GPU::Int>(toneCurveOverrideName,
                                              static_cast<int>(defaultCurve));
}

inline void setToneCurve(GPU::OverrideValues& values, ToneCurve curve)
{
    values.set(toneCurveOverrideName, static_cast<int>(curve));
}

// Every curve is computed and the override's one selected; with the override
// a constant at pipeline build, the compilers keep only that one.
inline GPU::Float3 applyToneCurve(const GPU::Int& curve, const GPU::Float3& linear)
{
    using namespace eacp::GPU;

    auto softShoulder =
        Shading::gammaEncode(Shading::softShoulder(linear, 0.8f), 2.2f);
    auto neutral = Shading::srgbEncode(Shading::khronosPbrNeutral(linear));
    auto aces = Shading::srgbEncode(Shading::acesFitted(linear));

    auto chosen = select(curve == static_cast<int>(ToneCurve::Aces), aces, linear);
    chosen = select(
        curve == static_cast<int>(ToneCurve::KhronosNeutral), neutral, chosen);
    return select(curve == static_cast<int>(ToneCurve::SoftShoulderGamma),
                  softShoulder,
                  chosen);
}
} // namespace BlenderSupport::Blocks
