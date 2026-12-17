#pragma once

#include "../Model/Mesh.h"

#include <cmath>
#include <cstdint>

namespace BlenderSupport::Detail
{
// Gives each triangle corner its own value of a vertex field, splitting a
// vertex only where a second corner needs a different value. Each morph
// stream follows the same remap as the base vertex stream.
template <typename V>
void assignCorners(Primitive& p, V Vertex::* field, const Vector<V>& values)
{
    auto used = Vector<std::uint8_t> {};
    used.resize(p.vertices.size(), 0);
    for (int i = 0; i < p.indices.size(); ++i)
    {
        auto& index = p.indices[i];
        if (used[index] && p.vertices[index].*field != values[i])
        {
            p.vertices.add(p.vertices[index]);
            for (auto& target: p.morphTargets)
                for (auto* stream:
                     {&target.positions, &target.normals, &target.tangents})
                    if (stream->size())
                        stream->add((*stream)[index]);
            index = p.vertices.size() - 1;
        }
        else
            used[index] = 1;
        p.vertices[index].*field = values[i];
    }
}

// eacp's normalize treats anything under its epsilon as no direction, which
// a millimetre-sized triangle's cross product already is.
inline Vec3 unitLengthOrZero(const Vec3& direction)
{
    auto squared = dot(direction, direction);
    return squared > 0.f ? direction * (1.f / std::sqrt(squared)) : Vec3 {};
}

inline Vec3 areaWeightedTriangleNormal(const Primitive& p, int firstCorner)
{
    auto a = p.vertices[p.indices[firstCorner]].position;
    auto b = p.vertices[p.indices[firstCorner + 1]].position;
    auto c = p.vertices[p.indices[firstCorner + 2]].position;
    return cross(b - a, c - a);
}

inline Vec3 triangleNormal(const Primitive& p, int firstCorner)
{
    return unitLengthOrZero(areaWeightedTriangleNormal(p, firstCorner));
}

inline void assignFlatNormals(Primitive& p)
{
    auto corners = Vector<Vec3> {};
    corners.reserve(p.indices.size());
    for (int i = 0; i + 2 < p.indices.size(); i += 3)
    {
        auto n = triangleNormal(p, i);
        corners.add({n, n, n});
    }
    assignCorners(p, &Vertex::normal, corners);
}
} // namespace BlenderSupport::Detail
