#pragma once

#include "../Common.h"

#include <BlenderSupport/Extraction/MeshExtraction.h>

#include <concepts>
#include <cstdint>

// Vertex layouts from compact to rich. A shader pulls the fields it reads with
// vertexInput(&Vertex::field), so the struct is the layout; a game's own vertex
// type works the same way when it has a Vec3 `position` and a static
// fromExtracted(mesh, index) like these.
namespace BlenderSupport::Blocks
{
// 24 bytes: what a flat-coloured, instance-tinted scene needs.
struct PositionNormalVertex final
{
    static PositionNormalVertex fromExtracted(const ExtractedMesh& mesh, int index);

    Vec3 position;
    Vec3 normal;
};

// 20 bytes: the normal as four signed shorts (w unused).
struct PackedPositionNormalVertex final
{
    static PackedPositionNormalVertex fromExtracted(const ExtractedMesh& mesh,
                                                    int index);

    Vec3 position;
    GPU::SNorm16x4 normal;
};

// 28 bytes: a per-vertex linear colour, 0..1 in four bytes.
struct PositionNormalColourVertex final
{
    static PositionNormalColourVertex fromExtracted(const ExtractedMesh& mesh,
                                                    int index);

    Vec3 position;
    Vec3 normal;
    GPU::UNorm8x4 colour;
};

// 32 bytes: one texture coordinate set.
struct PositionNormalUvVertex final
{
    static PositionNormalUvVertex fromExtracted(const ExtractedMesh& mesh,
                                                int index);

    Vec3 position;
    Vec3 normal;
    Vec2 uv;
};

static_assert(sizeof(PositionNormalVertex) == 24);
static_assert(sizeof(PackedPositionNormalVertex) == 20);
static_assert(sizeof(PositionNormalColourVertex) == 28);
static_assert(sizeof(PositionNormalUvVertex) == 32);

template <typename Vertex>
concept MeshVertex = requires(const ExtractedMesh& mesh, const Vertex& vertex) {
    { Vertex::fromExtracted(mesh, 0) } -> std::same_as<Vertex>;
    { vertex.position } -> std::convertible_to<Vec3>;
};

// A mesh on the CPU in one vertex layout, three indices per counter-clockwise
// triangle.
template <typename Vertex>
struct MeshGeometry final
{
    Vector<Vertex> vertices;
    Vector<std::uint32_t> indices;
};

// An extracted mesh's vertices in the layout Vertex keeps; attributes the
// mesh lacks come out as zero (normals as +y, colours as white).
template <MeshVertex Vertex>
MeshGeometry<Vertex> makeMeshGeometry(const ExtractedMesh& mesh)
{
    auto geometry = MeshGeometry<Vertex> {};
    geometry.vertices.reserve(mesh.getNumVertices());

    for (int index = 0; index < mesh.getNumVertices(); ++index)
        geometry.vertices.add(Vertex::fromExtracted(mesh, index));

    geometry.indices = mesh.indices;
    return geometry;
}
} // namespace BlenderSupport::Blocks
