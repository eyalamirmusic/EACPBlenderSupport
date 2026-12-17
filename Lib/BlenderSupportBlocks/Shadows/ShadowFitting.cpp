#include "ShadowFitting.h"

#include <BlenderSupport/Shadows/ShadowMaths.h>

#include <algorithm>
#include <cmath>

namespace BlenderSupport::Blocks
{
namespace
{
float snappedToStep(float value, float step)
{
    return step > 0.f ? std::round(value / step) * step : value;
}
} // namespace

OrthographicShadowFit fitOrthographicShadow(const Vec3& towardLight,
                                            const Vec3& focus,
                                            float halfExtent,
                                            float depthRange,
                                            int mapSize,
                                            bool snapToTexels)
{
    auto half = std::max(halfExtent, 1e-4f);
    auto halfDepth = std::max(depthRange, 1e-3f) * 0.5f;
    auto texel = 2.f * half / static_cast<float>(std::max(mapSize, 1));

    auto lightView = directionalLightView(towardLight * -1.f);
    auto centre = transformPoint(lightView, focus);

    auto x = snapToTexels ? snappedToStep(centre.x, texel) : centre.x;
    auto y = snapToTexels ? snappedToStep(centre.y, texel) : centre.y;

    auto projection = Mat4::orthographic(x - half,
                                         x + half,
                                         y - half,
                                         y + half,
                                         -(centre.z + halfDepth),
                                         -(centre.z - halfDepth));

    return {projection * lightView, texel};
}
} // namespace BlenderSupport::Blocks
