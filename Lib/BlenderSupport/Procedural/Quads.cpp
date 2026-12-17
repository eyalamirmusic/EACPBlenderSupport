#include "Quads.h"

#include <cstdint>

namespace BlenderSupport
{
namespace
{
constexpr Array<Vec2, 4> quadUvs {{{0.f, 0.f}, {1.f, 0.f}, {1.f, 1.f}, {0.f, 1.f}}};

std::uint32_t nextVertexIndex(const Primitive& primitive)
{
    return static_cast<std::uint32_t>(primitive.vertices.size());
}

void addQuadIndices(Primitive& primitive, std::uint32_t base)
{
    primitive.indices.add({base, base + 1, base + 2, base, base + 2, base + 3});
}
} // namespace

void appendQuad(Primitive& primitive,
                const Array<Vec3, 4>& corners,
                const Vec3& normal,
                const Vec4& colour)
{
    auto base = nextVertexIndex(primitive);

    for (int i = 0; i < 4; ++i)
    {
        auto vertex = Vertex {};
        vertex.position = corners[i];
        vertex.normal = normal;
        vertex.uv0 = quadUvs[i];
        vertex.colour = colour;
        primitive.vertices.add(vertex);
        primitive.bounds.include(vertex.position);
    }

    addQuadIndices(primitive, base);
}

void appendParallelogram(Primitive& primitive,
                         const Vec3& origin,
                         const Vec3& across,
                         const Vec3& up)
{
    auto normal = normalize(cross(across, up));
    auto direction = normalize(across);
    auto base = nextVertexIndex(primitive);
    auto corners =
        Array<Vec3, 4> {origin, origin + across, origin + across + up, origin + up};

    for (int i = 0; i < 4; ++i)
    {
        auto vertex = Vertex {};
        vertex.position = corners[i];
        vertex.normal = normal;
        vertex.tangent = {direction.x, direction.y, direction.z, 1.f};
        vertex.uv0 = quadUvs[i];
        primitive.vertices.add(vertex);
        primitive.bounds.include(corners[i]);
    }

    addQuadIndices(primitive, base);
}
} // namespace BlenderSupport
