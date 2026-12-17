#include "LocalShadowReceivers.h"

namespace BlenderSupport::Blocks
{
namespace
{
using namespace eacp::GPU;

Float largestAxisOf(const Float3& direction)
{
    return max(abs(direction.x()), max(abs(direction.y()), abs(direction.z())));
}
} // namespace

GPU::Float sampleSpotShadow(ComposedProgram& program,
                            const SpotShadowLookup& lookup,
                            const ShadowFilterChoice& filter,
                            const GPU::Float3& world,
                            const GPU::Float3& normal)
{
    using namespace eacp::GPU;

    if (filter.isFixedOff())
        return program.constant(1.f);

    auto distance = max(dot(world - lookup.lightPosition, lookup.lightAxis), 1e-3f);
    auto texelWorldSize = lookup.texelWorldSizePerDistance * distance;
    auto lifted = world + normal * (lookup.normalOffsetTexels * texelWorldSize);
    auto clip = lookup.clipOf(lifted);
    auto w = max(clip.w(), 1e-6f);
    auto projected = float4(clip.xyz() / w, 1.f);
    auto uv = float2(projected.x() * 0.5f + 0.5f, 0.5f - projected.y() * 0.5f);
    auto reference = min(projected.z(), 1.f);

    auto compareAt = [&](const Float2& at)
    { return sampleCompareLevel(lookup.maps, at, lookup.layer, reference); };

    auto lit = filter.average(program, uv, lookup.filterRadius, compareAt);
    return select(clip.w() > 0.f, lit, program.constant(1.f));
}

GPU::Float samplePointShadow(ComposedProgram& program,
                             const PointShadowLookup& lookup,
                             const GPU::Float3& world,
                             const GPU::Float3& normal)
{
    using namespace eacp::GPU;

    auto unbiased = largestAxisOf(world - lookup.lightPosition);
    auto texelWorldSize = lookup.texelWorldSizePerDistance * unbiased;
    auto toReceiver = world + normal * (lookup.normalOffsetTexels * texelWorldSize)
                      - lookup.lightPosition;
    auto major = max(largestAxisOf(toReceiver), 1e-4f);
    auto reference = lookup.farPlane * (major - lookup.nearPlane)
                     / ((lookup.farPlane - lookup.nearPlane) * major);
    auto spread =
        lookup.texelWorldSizePerDistance * lookup.filterSpacingTexels * major;

    auto tap = [&](float x, float y, float z)
    {
        auto offset = float3(program.constant(x), y, z) * spread;
        return sampleCompareLevel(
            lookup.map, toReceiver + offset, min(reference, 1.f));
    };

    return (tap(1.f, 1.f, 1.f) + tap(-1.f, -1.f, 1.f) + tap(1.f, -1.f, -1.f)
            + tap(-1.f, 1.f, -1.f))
           * 0.25f;
}
} // namespace BlenderSupport::Blocks
