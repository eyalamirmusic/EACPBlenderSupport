#pragma once

#include "MaterialColours.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace BlenderSupport
{
// Which vertex attributes extractMeshes fills; the arrays of the others stay
// empty. Colours are chosen by MeshExtractionOptions::colours.
struct VertexAttributes final
{
    bool positions = true;
    bool normals = true;
    bool tangents = false;
    bool uv0 = false;
    bool uv1 = false;
};

enum class VertexColours
{
    // No colour array.
    Omit,
    // The mesh's own COLOR_0, white where the file has none.
    FromMesh,
    // The material's colour: the palette's for its name, else its base colour.
    FromMaterial,
    // Both multiplied, as glTF shades them.
    FromMeshTimesMaterial
};

enum class NodeTransforms
{
    // Vertices in the scene's model space, each node's world matrix (and its
    // EXT_mesh_gpu_instancing instances) applied: one identity placement each.
    BakeIntoVertices,
    // Vertices in their mesh's own space, one placement per node (and
    // instance) that draws the mesh, for a game that instances it.
    KeepAsPlacements
};

enum class MeshGrouping
{
    // When baked, one mesh per material over the whole scene; when kept, one
    // per mesh and material.
    OnePerMaterial,
    // One per primitive: per node and primitive when baked, per mesh and
    // primitive when kept.
    OnePerPrimitive,
    // Every material in one mesh (the whole scene when baked, each mesh when
    // kept), usually with VertexColours::FromMaterial to tell them apart.
    OneForEverything
};

struct MeshExtractionOptions final
{
    VertexAttributes attributes;
    VertexColours colours = VertexColours::Omit;
    MaterialPalette palette;
    NodeTransforms transforms = NodeTransforms::BakeIntoVertices;
    MeshGrouping grouping = MeshGrouping::OnePerMaterial;
};

// Where a game draws an extracted mesh. A mirrored transform reverses the
// winding the mesh's front faces have on screen.
struct MeshPlacement final
{
    int nodeIndex = -1;
    Mat4 transform;
    bool mirrored = false;
};

// Flat arrays, one entry per vertex in each attribute asked for, and three
// indices per counter-clockwise triangle.
struct ExtractedMesh final
{
    int getNumVertices() const { return numVertices; }
    int getNumTriangles() const { return indices.size() / 3; }

    // -1 and an empty name for a primitive with no material, and for
    // MeshGrouping::OneForEverything.
    int materialIndex = -1;
    std::string materialName;

    // The palette's colour for the material, else its base colour, linear:
    // the flat colour a game would give each instance.
    Vec4 materialColour {1.f, 1.f, 1.f, 1.f};

    // The mesh it came from; -1 when baked from more than one.
    int meshIndex = -1;

    Vector<MeshPlacement> placements;

    Vector<Vec3> positions;
    Vector<Vec3> normals;
    Vector<Vec4> tangents;
    Vector<Vec2> uv0;
    Vector<Vec2> uv1;
    Vector<Vec4> colours;
    Vector<std::uint32_t> indices;

    // In the space the vertices are in, and the farthest vertex from its origin.
    Bounds bounds;
    float boundingRadius = 0.f;

    int numVertices = 0;
};

// The default scene's triangles (the first scene, or every root node, when
// there is no default), ready for a game's own vertex layout and shaders. Lines,
// points, skins and morph targets are left out: skinned and morphing meshes come
// in their bind pose. Meshes come in the order the scene first reaches them.
Vector<ExtractedMesh> extractMeshes(const Model& model,
                                    const MeshExtractionOptions& options = {});

// The first mesh for the material called `materialName`, or nullptr.
const ExtractedMesh* findExtractedMesh(const Vector<ExtractedMesh>& meshes,
                                       std::string_view materialName);
} // namespace BlenderSupport
