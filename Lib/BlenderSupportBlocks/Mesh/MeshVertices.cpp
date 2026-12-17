#include "MeshVertices.h"

namespace BlenderSupport::Blocks
{
namespace
{
Vec3 positionAt(const ExtractedMesh& mesh, int index)
{
    return index < mesh.positions.size() ? mesh.positions[index] : Vec3 {};
}

Vec3 normalAt(const ExtractedMesh& mesh, int index)
{
    return index < mesh.normals.size() ? mesh.normals[index] : Vec3 {0.f, 1.f, 0.f};
}

Vec4 colourAt(const ExtractedMesh& mesh, int index)
{
    return index < mesh.colours.size() ? mesh.colours[index]
                                       : Vec4 {1.f, 1.f, 1.f, 1.f};
}

Vec2 uvAt(const ExtractedMesh& mesh, int index)
{
    return index < mesh.uv0.size() ? mesh.uv0[index] : Vec2 {};
}
} // namespace

PositionNormalVertex PositionNormalVertex::fromExtracted(const ExtractedMesh& mesh,
                                                         int index)
{
    return {positionAt(mesh, index), normalAt(mesh, index)};
}

PackedPositionNormalVertex
    PackedPositionNormalVertex::fromExtracted(const ExtractedMesh& mesh, int index)
{
    auto normal = normalAt(mesh, index);
    return {positionAt(mesh, index),
            GPU::SNorm16x4::from(normal.x, normal.y, normal.z, 0.f)};
}

PositionNormalColourVertex
    PositionNormalColourVertex::fromExtracted(const ExtractedMesh& mesh, int index)
{
    auto colour = colourAt(mesh, index);
    return {positionAt(mesh, index),
            normalAt(mesh, index),
            GPU::UNorm8x4::fromFloats(colour.x, colour.y, colour.z, colour.w)};
}

PositionNormalUvVertex
    PositionNormalUvVertex::fromExtracted(const ExtractedMesh& mesh, int index)
{
    return {positionAt(mesh, index), normalAt(mesh, index), uvAt(mesh, index)};
}
} // namespace BlenderSupport::Blocks
