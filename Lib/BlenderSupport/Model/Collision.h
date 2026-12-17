#pragma once

#include "Extras.h"

#include "../Maths/Bounds.h"

#include <cstdint>
#include <string>

namespace BlenderSupport
{
// What a node's `collision` extra asks for. A name the library does not know
// ("ramp", "trigger") is Custom: the volume keeps the name in kind and has
// its box and triangles like any other.
enum class CollisionShape
{
    Box,
    Sphere,
    ConvexHull,
    TriangleMesh,
    Custom
};

// A box turned by rotation about its centre. Blender's cubes, scaled and
// turned, come through as one exactly.
struct OrientedBox
{
    Vec3 centre;
    Vec3 halfExtents;
    Quat rotation;

    bool isAxisAligned(float tolerance = 1e-4f) const;
    Bounds axisAlignedBounds() const;
    Vec3 corner(int index) const;
};

// A collision-only (or also drawn) object, in the model's world space at
// the scene's rest pose. box is its mesh's bounds placed by the node, its
// radius the box's largest half extent. points are the mesh's welded
// positions, and indices its triangles into them: the mesh for TriangleMesh,
// the points to build a hull from for ConvexHull.
struct CollisionVolume
{
    std::string name;
    std::string kind;
    CollisionShape shape = CollisionShape::TriangleMesh;
    int nodeIndex = -1;
    Mat4 world;
    OrientedBox box;
    float radius = 0;
    Vector<Vec3> points;
    Vector<std::uint32_t> indices;
    Extras extras;
};
} // namespace BlenderSupport
