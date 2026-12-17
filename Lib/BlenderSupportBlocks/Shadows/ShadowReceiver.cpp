#include "ShadowReceiver.h"

#include <array>

namespace BlenderSupport::Blocks
{
namespace
{
using Tap = std::array<float, 2>;

// Inside the unit disc; scaled by the filter's radius.
constexpr auto fourTaps = std::to_array<Tap>({
    {-0.55f, -0.2f},
    {0.2f, -0.55f},
    {0.55f, 0.2f},
    {-0.2f, 0.55f},
});

constexpr auto nineTaps = std::to_array<Tap>({
    {-nineTapSpacing, -nineTapSpacing},
    {0.f, -nineTapSpacing},
    {nineTapSpacing, -nineTapSpacing},
    {-nineTapSpacing, 0.f},
    {0.f, 0.f},
    {nineTapSpacing, 0.f},
    {-nineTapSpacing, nineTapSpacing},
    {0.f, nineTapSpacing},
    {nineTapSpacing, nineTapSpacing},
});

constexpr auto sixteenTaps = std::to_array<Tap>({
    {-0.94f, -0.4f},
    {0.95f, -0.77f},
    {-0.09f, -0.93f},
    {0.34f, 0.29f},
    {-0.92f, 0.46f},
    {-0.82f, 0.15f},
    {-0.38f, 0.28f},
    {-0.2f, -0.49f},
    {0.97f, 0.22f},
    {0.44f, -0.77f},
    {0.54f, 0.64f},
    {-0.26f, 0.95f},
    {0.2f, -0.1f},
    {0.06f, 0.52f},
    {-0.62f, -0.75f},
    {0.74f, -0.26f},
});
} // namespace

GPU::Float averageShadowComparisons(
    ComposedProgram& program,
    ShadowFilter filter,
    const GPU::Float2& uv,
    const GPU::Float& radius,
    const std::function<GPU::Float(const GPU::Float2&)>& compareAt)
{
    using namespace eacp::GPU;

    auto litAt = [&](const Tap& tap)
    {
        auto offset = float2(radius * tap[0], radius * tap[1]);
        return compareAt(uv + offset);
    };

    auto averageOf = [&](const auto& taps)
    {
        auto sum = litAt(taps[0]);

        for (std::size_t index = 1; index < taps.size(); ++index)
            sum = sum + litAt(taps[index]);

        return sum * (1.f / static_cast<float>(taps.size()));
    };

    switch (filter)
    {
        case ShadowFilter::Single:
            return compareAt(uv);
        case ShadowFilter::Taps4:
            return averageOf(fourTaps);
        case ShadowFilter::Taps9:
            return averageOf(nineTaps);
        case ShadowFilter::Taps16:
            return averageOf(sixteenTaps);
        case ShadowFilter::Off:
            break;
    }

    return program.constant(1.f);
}

GPU::Float averageShadowComparisons(
    ComposedProgram& program,
    const GPU::Int& filter,
    const GPU::Float2& uv,
    const GPU::Float& radius,
    const std::function<GPU::Float(const GPU::Float2&)>& compareAt)
{
    auto lit = program.var(1.f);

    for (auto choice: {ShadowFilter::Single,
                       ShadowFilter::Taps4,
                       ShadowFilter::Taps9,
                       ShadowFilter::Taps16})
        program.ifThen(filter == static_cast<int>(choice),
                       [&]
                       {
                           lit = averageShadowComparisons(
                               program, choice, uv, radius, compareAt);
                       });

    return lit.get();
}

GPU::Bool ShadowFilterChoice::whereFiltered(const GPU::Bool& condition) const
{
    if (overrideValue.has_value())
        return *overrideValue > 0 && condition;

    return condition;
}

GPU::Float ShadowFilterChoice::average(
    ComposedProgram& program,
    const GPU::Float2& uv,
    const GPU::Float& radius,
    const std::function<GPU::Float(const GPU::Float2&)>& compareAt) const
{
    if (overrideValue.has_value())
        return averageShadowComparisons(
            program, *overrideValue, uv, radius, compareAt);

    return averageShadowComparisons(program, fixed, uv, radius, compareAt);
}

GPU::Float sampleShadow(ComposedProgram& program,
                        const ShadowReceiverUniforms& shadow,
                        const GPU::Int& filter,
                        const GPU::Float3& world,
                        const GPU::Float3& normal)
{
    using namespace eacp::GPU;

    auto lifted = world + normal * shadow.parameters.z();
    auto clip = shadow.lightViewProjection * float4(lifted, 1.f);
    auto uv = float2(clip.x() * 0.5f + 0.5f, 0.5f - clip.y() * 0.5f);
    auto reference = clip.z();
    auto radius = shadow.parameters.y();

    auto inside = step(0.f, uv.x()) * step(uv.x(), 1.f) * step(0.f, uv.y())
                  * step(uv.y(), 1.f) * step(reference, 1.f);

    auto compareAt = [&](const Float2& at)
    { return sampleCompareLevel(shadow.map, at, reference); };

    auto lit = program.var(1.f);

    program.ifThen(
        filter > 0 && inside > 0.5f,
        [&]
        { lit = averageShadowComparisons(program, filter, uv, radius, compareAt); });

    return lit.get();
}
} // namespace BlenderSupport::Blocks
