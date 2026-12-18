#include "BloomChain.h"

#include <algorithm>

namespace BlenderSupport::Blocks
{
namespace
{
constexpr auto minimumKnee = 1e-5f;

int halvedDown(int extent)
{
    return std::max(extent / 2, 1);
}
} // namespace

Vector<BloomLevelSize> getBloomChainSizes(int width, int height, int mipCount)
{
    auto sizes = Vector<BloomLevelSize> {};

    if (width <= 0 || height <= 0)
        return sizes;

    auto count = std::clamp(mipCount, 1, maxBloomMipCount);
    auto level = BloomLevelSize {halvedDown(width), halvedDown(height)};

    while (sizes.size() < count)
    {
        sizes.add(level);

        if (level.width == 1 && level.height == 1)
            break;

        level = {halvedDown(level.width), halvedDown(level.height)};
    }

    return sizes;
}

Vec4 getBloomThresholdCurve(float threshold, float softKnee)
{
    if (threshold <= 0.f)
        return {};

    auto knee = std::max(threshold * std::clamp(softKnee, 0.f, 1.f), minimumKnee);
    return {threshold, threshold - knee, knee * 2.f, 0.25f / knee};
}

Vec3 applyBloomThreshold(const Vec3& colour, float threshold, float softKnee)
{
    auto curve = getBloomThresholdCurve(threshold, softKnee);

    if (curve.x <= 0.f)
        return colour;

    auto brightest = std::max(colour.x, std::max(colour.y, colour.z));
    auto knee = std::clamp(brightest - curve.y, 0.f, curve.z);
    knee = curve.w * knee * knee;

    auto kept = std::max(knee, brightest - curve.x) / std::max(brightest, 1e-4f);
    return colour * kept;
}
} // namespace BlenderSupport::Blocks
