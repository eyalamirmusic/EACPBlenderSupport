#pragma once

#include "../Shading/ToneCurve.h"
#include "../Shadows/ShadowReceiver.h"

#include <optional>

// The overrides the blocks declare are a program's only variants: a shadow
// filter and a tone curve. Metal, Vulkan and WebGPU build one blob per
// program and specialise it per pipeline, so they need no list; D3D12 needs
// each set of values a game draws with listed in its shader set
// (visitWithOverrides), or compiles it from source on first use. These build
// that list as the product of the knobs a program declares, extended by a
// game's own values. Header-only, for the shader tool.
namespace BlenderSupport::Blocks
{
struct BlockVariant final
{
    std::optional<ShadowFilter> shadowFilter;
    std::optional<ToneCurve> toneCurve;

    GPU::OverrideValues addTo(GPU::OverrideValues values) const
    {
        if (shadowFilter.has_value())
            setShadowFilter(values, *shadowFilter);

        if (toneCurve.has_value())
            setToneCurve(values, *toneCurve);

        return values;
    }
};

// Every pairing of the filters and curves given, on top of `base`. An empty
// list leaves that knob out, for a program that does not declare it.
inline Vector<GPU::OverrideValues>
    makeBlockVariants(const Vector<ShadowFilter>& filters,
                      const Vector<ToneCurve>& curves,
                      const GPU::OverrideValues& base = {})
{
    auto filterChoices = Vector<std::optional<ShadowFilter>> {};
    auto curveChoices = Vector<std::optional<ToneCurve>> {};

    for (auto filter: filters)
        filterChoices.add(filter);

    for (auto curve: curves)
        curveChoices.add(curve);

    if (filterChoices.empty())
        filterChoices.add(std::nullopt);

    if (curveChoices.empty())
        curveChoices.add(std::nullopt);

    auto variants = Vector<GPU::OverrideValues> {};

    for (const auto& filter: filterChoices)
        for (const auto& curve: curveChoices)
            variants.add(BlockVariant {filter, curve}.addTo(base));

    return variants;
}

inline Vector<ShadowFilter> listAllShadowFilters()
{
    return {ShadowFilter::Off,
            ShadowFilter::Single,
            ShadowFilter::Taps4,
            ShadowFilter::Taps9,
            ShadowFilter::Taps16};
}

inline Vector<ToneCurve> listAllToneCurves()
{
    return {ToneCurve::None,
            ToneCurve::SoftShoulderGamma,
            ToneCurve::KhronosNeutral,
            ToneCurve::Aces};
}
} // namespace BlenderSupport::Blocks
