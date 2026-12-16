#include <BlenderSupport/BlenderSupport.h>

#include <NanoTest/NanoTest.h>

#include <cmath>

using namespace nano;
using namespace BlenderSupport;
using eacp::Maths::dot;

namespace
{
bool nearlyEqual(float a, float b, float allowed = 1e-4f)
{
    return std::abs(a - b) <= allowed;
}

Vec3 triangleNormal(const Primitive& primitive, int firstIndex)
{
    const auto& a = primitive.vertices[primitive.indices[firstIndex]].position;
    const auto& b = primitive.vertices[primitive.indices[firstIndex + 1]].position;
    const auto& c = primitive.vertices[primitive.indices[firstIndex + 2]].position;
    return cross(b - a, c - a);
}

Vec3 triangleCentre(const Primitive& primitive, int firstIndex)
{
    const auto& a = primitive.vertices[primitive.indices[firstIndex]].position;
    const auto& b = primitive.vertices[primitive.indices[firstIndex + 1]].position;
    const auto& c = primitive.vertices[primitive.indices[firstIndex + 2]].position;
    return (a + b + c) / 3.f;
}
} // namespace

auto tSphereCounts = test("Procedural/sphereHasTheExpectedCounts") = []
{
    auto sphere = makeUvSphere({.radius = 2.f, .segments = 8, .rings = 4});

    check(sphere.vertices.size() == 9 * 5);
    check(sphere.indices.size() == 3 * (8 * 4 * 2 - 2 * 8));
    check(sphere.topology == Topology::Triangles);

    for (auto index: sphere.indices)
        check(index < static_cast<std::uint32_t>(sphere.vertices.size()));
};

auto tSphereSurface = test("Procedural/sphereVerticesLieOnTheRadius") = []
{
    auto sphere = makeUvSphere({.radius = 2.f, .segments = 12, .rings = 6});

    for (const auto& vertex: sphere.vertices)
    {
        check(nearlyEqual(length(vertex.position), 2.f));
        check(nearlyEqual(length(vertex.normal), 1.f));
        check(nearlyEqual(dot(vertex.normal, vertex.position), 2.f));

        auto tangent = Vec3 {vertex.tangent.x, vertex.tangent.y, vertex.tangent.z};
        check(nearlyEqual(dot(tangent, vertex.normal), 0.f));
        check(vertex.tangent.w == 1.f);
    }

    check(nearlyEqual(sphere.bounds.minimum.y, -2.f));
    check(nearlyEqual(sphere.bounds.maximum.y, 2.f));
    check(nearlyEqual(sphere.bounds.maximum.z, 2.f));
};

auto tSphereWinding = test("Procedural/sphereFrontFacesPointOutward") = []
{
    auto sphere = makeUvSphere({.radius = 1.f, .segments = 16, .rings = 8});

    for (int index = 0; index < sphere.indices.size(); index += 3)
        check(dot(triangleNormal(sphere, index), triangleCentre(sphere, index))
              > 0.f);
};

auto tGridFactors = test("Procedural/gridFactorSpansZeroToOne") = []
{
    check(gridFactor(0, 5) == 0.f);
    check(gridFactor(4, 5) == 1.f);
    check(nearlyEqual(gridFactor(1, 5), 0.25f));
    check(gridFactor(0, 1) == 0.f);
};

auto tGridLayout = test("Procedural/materialGridSweepsMetallicAndRoughness") = []
{
    auto settings = MaterialGridSettings {};
    settings.roughnessSteps = 4;
    settings.metallicSteps = 3;
    settings.spacing = 2.f;
    settings.sphere.radius = 0.5f;
    auto model = makeMaterialGrid(settings);

    check(model.materials.size() == 12);
    check(model.meshes.size() == 12);
    check(model.nodes.size() == 12);
    check(model.scenes.size() == 1 && model.scenes[0].roots.size() == 12);
    check(model.lights.empty());

    const auto& first = model.materials[0];
    const auto& last = model.materials[11];
    check(first.metallicFactor == 0.f && first.roughnessFactor == 0.f);
    check(last.metallicFactor == 1.f && last.roughnessFactor == 1.f);

    const auto& sixth = model.materials[model.nodes[6].meshIndex];
    check(sixth.metallicFactor == 0.5f);
    check(nearlyEqual(sixth.roughnessFactor, 2.f / 3.f));

    check(model.nodes[0].local.translation.x < model.nodes[3].local.translation.x);
    check(model.nodes[0].local.translation.y < model.nodes[11].local.translation.y);

    check(nearlyEqual(model.bounds.minimum.x, -3.5f));
    check(nearlyEqual(model.bounds.maximum.x, 3.5f));
    check(nearlyEqual(model.bounds.minimum.y, -2.5f));
    check(nearlyEqual(model.bounds.maximum.y, 2.5f));
};
