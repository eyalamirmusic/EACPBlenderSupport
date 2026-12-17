#pragma once

#include "../Model/Model.h"

#include <string_view>

namespace BlenderSupport
{
// The node extra naming a collision volume's kind, and the one that keeps
// its mesh drawn as well.
inline constexpr std::string_view collisionExtra = "collision";
inline constexpr std::string_view collisionDrawnExtra = "collisionDrawn";

// "box", "sphere", "convex" (or "convexHull", "hull"), "mesh" (or
// "triangleMesh", "trimesh"), in any case; anything else is Custom.
CollisionShape getCollisionShapeForKind(std::string_view kind);

bool isCollisionNode(const Node& node);

// The box local bounds make once placed by world: its centre, its half
// extents scaled by world's scale, and world's rotation.
OrientedBox placeBoundsAsOrientedBox(const Bounds& local, const Mat4& world);

// Fills model.collisionVolumes from the default scene's nodes whose
// `collision` extra is a string. Their meshes stop being drawn unless the
// node's `collisionDrawn` extra is true, and a mesh no drawn node uses any
// more leaves model.meshes, levelOfDetailChains following the indices that
// move; a hidden node's own chain goes, with its levels' meshes. A node with no mesh, a Blender empty, is the
// cube from -1 to 1 placed by the node. The glTF importer calls it.
void separateCollisionVolumes(Model& model);
} // namespace BlenderSupport
