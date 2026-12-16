#pragma once

#include "GltfImporter.h"

#include <string_view>

namespace BlenderSupport
{
// Wavefront OBJ with its MTL materials: static meshes only. Every `o` object
// becomes a mesh under a node of its own, and every material it uses a
// primitive. Faces are fanned into triangles, faces without normals get flat
// ones, and UVs are flipped to glTF's top-left origin. MTL colours map onto
// the metallic-roughness material (Kd, d/Tr, Ke, Ns or Pr, Pm, map_Kd).
ImportResult importObj(const FilePath& file);

// The file's contents; mtllib and map_Kd names are read from `directory`.
ImportResult importObjText(std::string_view text, const FilePath& directory = {});
} // namespace BlenderSupport
