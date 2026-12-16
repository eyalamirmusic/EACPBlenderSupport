#pragma once

#include "../Maths/Bounds.h"

#include <eacp/Core/Maths/Vec.h>
#include <eacp/Core/Utils/Containers.h>

#include <cstdint>
#include <string>

namespace BlenderSupport
{
struct Vertex
{
    eacp::Maths::Vec3 position, normal;
    eacp::Maths::Vec4 tangent;
    eacp::Maths::Vec2 uv0, uv1;
    eacp::Maths::Vec4 colour {1, 1, 1, 1};
    eacp::Array<std::uint16_t, 4> joints {};
    eacp::Maths::Vec4 weights;
};

struct MorphTarget
{
    eacp::Vector<eacp::Maths::Vec3> positions, normals, tangents;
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
    eacp::Vector<Vertex> vertices;
    eacp::Vector<std::uint32_t> indices;
    int materialIndex = -1;
    eacp::Vector<MorphTarget> morphTargets;
    Bounds bounds;
};

struct Mesh
{
    std::string name;
    eacp::Vector<Primitive> primitives;
    eacp::Vector<float> weights;
    Bounds bounds;
};
} // namespace BlenderSupport
