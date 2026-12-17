#include "LumaWeightedResolve.h"

#include <algorithm>

namespace BlenderSupport
{
namespace
{
constexpr auto smallestExpansionDivisor = 1e-3f;
}

float resolveLuma(const Vec3& radiance)
{
    return 0.2126f * radiance.x + 0.7152f * radiance.y + 0.0722f * radiance.z;
}

Vec3 compressForResolve(const Vec3& radiance, float weight)
{
    auto luma = std::max(resolveLuma(radiance), 0.f);
    return radiance * (1.f / (1.f + weight * luma));
}

Vec3 expandAfterResolve(const Vec3& stored, float weight)
{
    auto luma = std::max(resolveLuma(stored), 0.f);
    auto divisor = std::max(1.f - weight * luma, smallestExpansionDivisor);
    return stored * (1.f / divisor);
}
} // namespace BlenderSupport
