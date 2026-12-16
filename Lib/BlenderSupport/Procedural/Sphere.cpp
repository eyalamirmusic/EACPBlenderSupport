#include "Sphere.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace BlenderSupport
{
namespace
{
Vertex sphereVertex(float radius, float u, float v)
{
    auto theta = v * std::numbers::pi_v<float>;
    auto phi = u * 2.f * std::numbers::pi_v<float>;
    auto sinTheta = std::sin(theta);

    auto normal =
        Vec3 {sinTheta * std::sin(phi), std::cos(theta), sinTheta * std::cos(phi)};

    auto vertex = Vertex {};
    vertex.position = normal * radius;
    vertex.normal = normal;
    vertex.tangent = {std::cos(phi), 0.f, -std::sin(phi), 1.f};
    vertex.uv0 = {u, v};
    return vertex;
}
} // namespace

Primitive makeUvSphere(const SphereSettings& settings)
{
    auto segments = std::max(settings.segments, 3);
    auto rings = std::max(settings.rings, 2);
    auto columns = static_cast<std::uint32_t>(segments + 1);

    auto primitive = Primitive {};
    primitive.materialIndex = settings.materialIndex;

    for (int ring = 0; ring <= rings; ++ring)
    {
        for (int segment = 0; segment <= segments; ++segment)
        {
            auto u = static_cast<float>(segment) / static_cast<float>(segments);
            auto v = static_cast<float>(ring) / static_cast<float>(rings);
            auto vertex = sphereVertex(settings.radius, u, v);
            primitive.vertices.add(vertex);
            primitive.bounds.include(vertex.position);
        }
    }

    for (int ring = 0; ring < rings; ++ring)
    {
        for (int segment = 0; segment < segments; ++segment)
        {
            auto topLeft = static_cast<std::uint32_t>(ring) * columns
                           + static_cast<std::uint32_t>(segment);
            auto topRight = topLeft + 1;
            auto bottomLeft = topLeft + columns;
            auto bottomRight = bottomLeft + 1;

            if (ring != rings - 1)
                primitive.indices.add({topLeft, bottomLeft, bottomRight});

            if (ring != 0)
                primitive.indices.add({topLeft, bottomRight, topRight});
        }
    }

    return primitive;
}
} // namespace BlenderSupport
