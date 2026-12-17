#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
enum class NormalShading
{
    // The file's normals: from Blender, flat faces, sharp edges, custom
    // normals and Smooth by Angle as the artist shaded them.
    AsAuthored,

    // Every triangle shaded with its own face normal.
    Flat,

    // Each corner averages the faces meeting at its position whose normals
    // are within the smoothing angle of its own face's.
    SmoothByAngle
};

// How far apart two vertices' attributes may be for welding to merge them.
// Directions (normals, tangents) compare as the distance between unit
// vectors; morph target deltas compare by the position and normal tolerances.
struct WeldTolerances
{
    float position = 1e-5f;
    float normal = 1e-3f;
    float tangent = 1e-3f;
    float textureCoordinate = 1e-5f;
    float colour = 1e-3f;
    float skinWeight = 1e-3f;
};

struct MeshProcessing
{
    NormalShading normals = NormalShading::AsAuthored;
    float smoothingAngleDegrees = 30.f;

    // Merges vertices every kept attribute of which matches, after the
    // normals are set: corners Blender split for a UV seam or a sharp edge
    // that no longer shows, or a quantised export's duplicates.
    bool weldVertices = false;
    WeldTolerances weldTolerances;
};

// Merges the vertices of a primitive whose attributes (position, normal,
// tangent, both UV sets, colour, joints and weights, and every morph
// target's deltas) match within the tolerances, and points the indices at
// the survivors. Vertices keep their first appearance's order.
void weldMatchingVertices(Primitive& primitive,
                          const WeldTolerances& tolerances = {});

// Triangles only; other topologies are left as they are.
void replaceNormalsWithFaceNormals(Primitive& primitive);
void replaceNormalsWithSmoothNormalsByAngle(Primitive& primitive,
                                            float smoothingAngleDegrees);

// Applies the processing to every primitive of the model. Where normals
// change, tangents the primitive had are generated again (MikkTSpace) for the
// UV set its material's normal map reads.
void processMeshes(Model& model, const MeshProcessing& processing);
} // namespace BlenderSupport
