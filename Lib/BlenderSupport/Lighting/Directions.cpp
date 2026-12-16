#include "Directions.h"

#include <eacp/Core/Maths/Constants.h>

#include <algorithm>
#include <cmath>

namespace BlenderSupport
{
using eacp::Maths::pi;
using eacp::Maths::twoPi;

Vec2 equirectUv(const Vec3& direction)
{
    auto unit = normalize(direction);
    auto u = 0.5f + std::atan2(unit.z, unit.x) / twoPi;
    auto v = std::acos(std::clamp(unit.y, -1.f, 1.f)) / pi;
    return {u, v};
}

Vec3 equirectDirection(const Vec2& uv)
{
    auto azimuth = (uv.x - 0.5f) * twoPi;
    auto polar = uv.y * pi;
    auto ring = std::sin(polar);
    return {ring * std::cos(azimuth), std::cos(polar), ring * std::sin(azimuth)};
}

CubeFaceBasis cubeFaceBasis(int face)
{
    switch (face)
    {
        case 0:
            return {{1.f, 0.f, 0.f}, {0.f, 0.f, -1.f}, {0.f, -1.f, 0.f}};
        case 1:
            return {{-1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}, {0.f, -1.f, 0.f}};
        case 2:
            return {{0.f, 1.f, 0.f}, {1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}};
        case 3:
            return {{0.f, -1.f, 0.f}, {1.f, 0.f, 0.f}, {0.f, 0.f, -1.f}};
        case 4:
            return {{0.f, 0.f, 1.f}, {1.f, 0.f, 0.f}, {0.f, -1.f, 0.f}};
        default:
            return {{0.f, 0.f, -1.f}, {-1.f, 0.f, 0.f}, {0.f, -1.f, 0.f}};
    }
}

Vec3 cubeFaceDirection(int face, const Vec2& uv)
{
    auto basis = cubeFaceBasis(face);
    auto across = uv.x * 2.f - 1.f;
    auto downwards = uv.y * 2.f - 1.f;
    return basis.forward + basis.right * across + basis.down * downwards;
}
} // namespace BlenderSupport
