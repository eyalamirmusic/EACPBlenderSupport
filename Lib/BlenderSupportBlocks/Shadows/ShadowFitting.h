#pragma once

#include "../Common.h"

namespace BlenderSupport::Blocks
{
struct OrthographicShadowFit final
{
    Mat4 viewProjection;
    // How wide one shadow-map texel is in world units.
    float texelWorldSize = 0.f;
};

// A directional light's single orthographic shadow map: a square of
// 2 * halfExtent world units around `focus`, depthRange deep centred on it,
// seen from towardLight (the direction toward the light). With snapToTexels
// the square's centre moves in whole texels of the light's view, rooted at
// the world origin, so the shadows do not shimmer as the focus moves.
OrthographicShadowFit fitOrthographicShadow(const Vec3& towardLight,
                                            const Vec3& focus,
                                            float halfExtent,
                                            float depthRange,
                                            int mapSize,
                                            bool snapToTexels);
} // namespace BlenderSupport::Blocks
