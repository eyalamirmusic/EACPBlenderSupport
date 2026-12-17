#pragma once

#include "Extras.h"

#include "../Maths/Bounds.h"

#include <cstdint>
#include <string>

namespace BlenderSupport
{
struct Vertex
{
    Vec3 position, normal;
    Vec4 tangent;
    Vec2 uv0, uv1;
    Vec4 colour {1, 1, 1, 1};
    Array<std::uint16_t, 4> joints {};
    Vec4 weights;
};

struct MorphTarget
{
    Vector<Vec3> positions, normals, tangents;
};

enum class Topology
{
    Points,
    Lines,
    Triangles
};

struct Primitive
{
    Topology topology = Topology::Triangles;
    Vector<Vertex> vertices;
    Vector<std::uint32_t> indices;
    int materialIndex = -1;
    Vector<MorphTarget> morphTargets;
    Bounds bounds;
};

struct Mesh
{
    std::string name;
    Vector<Primitive> primitives;
    Vector<float> weights;
    Bounds bounds;
    Extras extras;
};
} // namespace BlenderSupport
