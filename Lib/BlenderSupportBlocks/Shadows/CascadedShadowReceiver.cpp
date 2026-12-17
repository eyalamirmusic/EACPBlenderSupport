#include "CascadedShadowReceiver.h"

namespace BlenderSupport::Blocks
{
namespace
{
using namespace eacp::GPU;

// What every lookup of one receiver shares.
struct CascadeLookupInputs final
{
    ComposedProgram& program;
    const CascadedShadowReceiverUniforms& shadow;
    const Int& filter;
    const Float3& world;
    const Float3& normal;
};

Float viewDepthOf(const CascadedShadowReceiverUniforms& shadow, const Float3& world)
{
    return dot(world, shadow.viewDepthAxis.xyz()) + shadow.viewDepthAxis.w();
}

Float countSplitsPassed(const Float4& farDistances, const Float& viewDepth)
{
    auto passed = [&](const Float& end)
    { return select(viewDepth > end, 1.f, 0.f); };

    return passed(farDistances.x()) + passed(farDistances.y())
           + passed(farDistances.z()) + passed(farDistances.w());
}

template <typename Value>
Value pickForCascade(const Float& cascade,
                     const Value& first,
                     const Value& second,
                     const Value& third,
                     const Value& fourth)
{
    return select(
        cascade < 0.5f,
        first,
        select(cascade < 1.5f, second, select(cascade < 2.5f, third, fourth)));
}

Float pickComponent(const Float4& values, const Float& cascade)
{
    return pickForCascade(cascade, values.x(), values.y(), values.z(), values.w());
}

Float4 clipInCascade(const CascadedShadowReceiverUniforms& shadow,
                     const Float& cascade,
                     const Float3& world)
{
    auto point = float4(world, 1.f);
    return pickForCascade(cascade,
                          shadow.viewProjections[0] * point,
                          shadow.viewProjections[1] * point,
                          shadow.viewProjections[2] * point,
                          shadow.viewProjections[3] * point);
}

// The cascade's filtered comparison, or outsideValue where the receiver falls
// outside the cascade's square: a slice's far band, read from the next
// cascade, can reach past that cascade's corners.
Float filteredLookupInCascade(const CascadeLookupInputs& inputs,
                              const Float& cascade,
                              const Float& outsideValue)
{
    const auto& shadow = inputs.shadow;
    auto texelWorldSize = pickComponent(shadow.texelWorldSizes, cascade);
    auto lifted =
        inputs.world + inputs.normal * (texelWorldSize * shadow.parameters.z());
    auto clip = clipInCascade(shadow, cascade, lifted);
    auto uv = float2(clip.x() * 0.5f + 0.5f, 0.5f - clip.y() * 0.5f);
    auto reference = min(clip.z(), 1.f);
    auto layer = toInt(cascade);

    auto inside = step(0.f, uv.x()) * step(uv.x(), 1.f) * step(0.f, uv.y())
                  * step(uv.y(), 1.f);

    auto compareAt = [&](const Float2& at)
    { return sampleCompareLevel(shadow.maps, at, layer, reference); };

    auto filtered = averageShadowComparisons(
        inputs.program, inputs.filter, uv, shadow.parameters.y(), compareAt);

    return select(inside > 0.5f, filtered, outsideValue);
}

// Over the far band of the receiver's slice, mixes `lit` toward the next
// cascade's lookup, or toward full light past the last cascade.
void fadeIntoNextCascade(const CascadeLookupInputs& inputs,
                         const Float& cascade,
                         const Float& towardNext,
                         Var<Float>& lit)
{
    auto& program = inputs.program;
    auto next = cascade + 1.f;
    auto nextLit = program.var(1.f);

    program.ifThen(next < inputs.shadow.parameters.w(),
                   [&]
                   { nextLit = filteredLookupInCascade(inputs, next, lit.get()); });

    lit = mix(lit.get(), nextLit.get(), towardNext);
}
} // namespace

GPU::Float cascadeIndexAt(const CascadedShadowReceiverUniforms& shadow,
                          const GPU::Float3& world)
{
    return countSplitsPassed(shadow.farDistances, viewDepthOf(shadow, world));
}

GPU::Float sampleShadow(ComposedProgram& program,
                        const CascadedShadowReceiverUniforms& shadow,
                        const GPU::Int& filter,
                        const GPU::Float3& world,
                        const GPU::Float3& normal)
{
    auto inputs = CascadeLookupInputs {program, shadow, filter, world, normal};
    auto viewDepth = viewDepthOf(shadow, world);
    auto cascade = countSplitsPassed(shadow.farDistances, viewDepth);
    auto numCascades = shadow.parameters.w();

    auto lit = program.var(1.f);

    program.ifThen(
        filter > 0 && cascade < numCascades,
        [&]
        {
            lit = filteredLookupInCascade(inputs, cascade, program.constant(1.f));

            auto blendStart = pickComponent(shadow.blendStartDistances, cascade);
            auto end = pickComponent(shadow.farDistances, cascade);
            auto towardNext = clamp(
                (viewDepth - blendStart) / max(end - blendStart, 1e-4f), 0.f, 1.f);

            program.ifThen(
                towardNext > 0.f,
                [&] { fadeIntoNextCascade(inputs, cascade, towardNext, lit); });
        });

    return lit.get();
}
} // namespace BlenderSupport::Blocks
