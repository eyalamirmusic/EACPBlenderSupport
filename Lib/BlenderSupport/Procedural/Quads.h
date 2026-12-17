#pragma once

#include "../Model/Mesh.h"

namespace BlenderSupport
{
// Appends a quad as two triangles: the corners counter-clockwise seen from the
// front, sharing one normal and vertex colour, with uv0 running (0, 0), (1, 0),
// (1, 1), (0, 1) around them. The primitive's bounds take the corners in.
void appendQuad(Primitive& primitive,
                const Array<Vec3, 4>& corners,
                const Vec3& normal,
                const Vec4& colour = {1.f, 1.f, 1.f, 1.f});

// Appends the parallelogram origin, origin + across, origin + across + up,
// origin + up, facing cross(across, up), its tangent along `across`.
void appendParallelogram(Primitive& primitive,
                         const Vec3& origin,
                         const Vec3& across,
                         const Vec3& up);
} // namespace BlenderSupport
