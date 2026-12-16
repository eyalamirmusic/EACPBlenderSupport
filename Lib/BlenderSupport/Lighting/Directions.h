#pragma once

#include "../Common.h"

namespace BlenderSupport
{
// The equirectangular mapping Blender's world texture and Khronos'
// glTF-Sample-Viewer use, in glTF's Y-up frame:
//   u = 0.5 + atan2(d.z, d.x) / 2pi    (the image centre looks along +X)
//   v = acos(d.y) / pi                 (row 0 is straight up)
Vec2 equirectUv(const Vec3& direction);
Vec3 equirectDirection(const Vec2& uv);

// Cube faces in eacp's upload order, +X, -X, +Y, -Y, +Z, -Z, each face's row 0
// at the top: the convention every backend samples a cube with.
constexpr auto cubeFaceCount = 6;

struct CubeFaceBasis
{
    Vec3 forward;
    Vec3 right;
    Vec3 down;
};

CubeFaceBasis cubeFaceBasis(int face);

// The unnormalised direction through (u, v) of a face, u and v in [0, 1] from
// the face's top-left corner.
Vec3 cubeFaceDirection(int face, const Vec2& uv);
} // namespace BlenderSupport
