#pragma once

#include <BlenderSupport/BlenderSupport.h>

#include <NanoTest/NanoTest.h>

#include <algorithm>
#include <string>

// Every triangle corner of a model as it is drawn (world space, through the
// scene's nodes), so a quantised export, whose positions sit under an extra
// node that scales them back, compares with the full float export.
namespace DrawnCorners
{
using namespace BlenderSupport;

struct Corner
{
    Vec3 position, normal;
    Vec4 tangent;
    Vec2 uv0;
};

struct DrawnMesh
{
    std::string name;
    Vector<Corner> corners;
};

inline Vector<DrawnMesh> drawnMeshes(const Model& model)
{
    auto meshes = Vector<DrawnMesh> {};

    visitSceneNodes(
        model,
        [&](int nodeIndex, const Mat4& world)
        {
            const auto& node = model.nodes[nodeIndex];
            if (node.meshIndex < 0)
                return;

            const auto& mesh = model.meshes[node.meshIndex];
            auto& drawn = meshes.emplace_back();
            drawn.name = mesh.name;

            for (const auto& primitive: mesh.primitives)
                for (auto index: primitive.indices)
                {
                    const auto& v = primitive.vertices[index];
                    auto tangent = normalize(
                        eacp::Maths::transformDirection(world, v.tangent.xyz()));
                    drawn.corners.add(Corner {
                        transformPoint(world, v.position),
                        normalize(eacp::Maths::transformDirection(world, v.normal)),
                        {tangent.x, tangent.y, tangent.z, v.tangent.w},
                        v.uv0});
                }
        });

    std::stable_sort(meshes.begin(),
                     meshes.end(),
                     [](const DrawnMesh& a, const DrawnMesh& b)
                     { return a.name < b.name; });
    return meshes;
}

inline float largestExtent(const Model& model)
{
    auto size = model.bounds.size();
    return std::max({size.x, size.y, size.z});
}

struct Tolerances
{
    float position = 1e-5f;
    float normalCosine = 0.999f;
    float textureCoordinate = 1e-5f;
    bool tangents = true;
    bool textureCoordinates = true;
};

struct Mismatches
{
    int position = 0, normal = 0, tangent = 0, textureCoordinate = 0;
};

// meshopt's index codec keeps the triangles in order and their winding, but
// may start each one at another corner.
inline int findTriangleRotation(const DrawnMesh& expected,
                                const DrawnMesh& actual,
                                int firstCorner)
{
    auto best = 0;
    auto bestDistance = 0.f;
    for (int rotation = 0; rotation < 3; ++rotation)
    {
        auto distance = 0.f;
        for (int k = 0; k < 3; ++k)
            distance +=
                length(expected.corners[firstCorner + k].position
                       - actual.corners[firstCorner + (k + rotation) % 3].position);
        if (rotation == 0 || distance < bestDistance)
        {
            best = rotation;
            bestDistance = distance;
        }
    }
    return best;
}

inline Mismatches countMismatches(const DrawnMesh& expected,
                                  const DrawnMesh& actual,
                                  const Tolerances& tolerances)
{
    auto found = Mismatches {};

    for (int i = 0; i < expected.corners.size(); ++i)
    {
        auto first = i - i % 3;
        auto rotation = findTriangleRotation(expected, actual, first);
        const auto& a = expected.corners[i];
        const auto& b = actual.corners[first + (i - first + rotation) % 3];

        if (length(a.position - b.position) > tolerances.position)
            ++found.position;
        if (dot(a.normal, b.normal) < tolerances.normalCosine)
            ++found.normal;
        auto neitherHasTangents = a.tangent == Vec4 {} && b.tangent == Vec4 {};
        if (tolerances.tangents && !neitherHasTangents
            && (dot(a.tangent.xyz(), b.tangent.xyz())
                    < tolerances.normalCosine - 0.01f
                || (a.tangent.w < 0) != (b.tangent.w < 0)))
            ++found.tangent;
        if (tolerances.textureCoordinates
            && length(a.uv0 - b.uv0) > tolerances.textureCoordinate)
            ++found.textureCoordinate;
    }
    return found;
}

// The same meshes, the same triangles in the same order, each corner within
// the tolerances of the expected model's.
inline void checkSameCorners(const Model& expected,
                             const Model& actual,
                             const Tolerances& tolerances)
{
    auto expectedMeshes = drawnMeshes(expected);
    auto actualMeshes = drawnMeshes(actual);
    nano::check(expectedMeshes.size() == actualMeshes.size(), "the same meshes");

    for (int m = 0; m < std::min(expectedMeshes.size(), actualMeshes.size()); ++m)
    {
        const auto& e = expectedMeshes[m];
        const auto& a = actualMeshes[m];
        nano::check(e.name == a.name, e.name + " drawn as " + a.name);
        nano::check(e.corners.size() == a.corners.size(),
                    e.name + " has the same triangles");
        if (e.corners.size() != a.corners.size())
            continue;

        auto found = countMismatches(e, a, tolerances);
        nano::check(found.position == 0, e.name + " positions");
        nano::check(found.normal == 0, e.name + " normals");
        nano::check(found.tangent == 0, e.name + " tangents");
        nano::check(found.textureCoordinate == 0, e.name + " UVs");
    }
}
} // namespace DrawnCorners
