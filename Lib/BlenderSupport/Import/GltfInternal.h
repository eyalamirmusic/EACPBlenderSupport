#pragma once

#include "GltfImporter.h"

#include <cgltf.h>

namespace BlenderSupport::Detail
{
Vector<std::uint8_t> loadUri(const char* uri, const FilePath& directory);
std::string importMaterials(const cgltf_data&, Model&, const FilePath& directory);
std::string importMeshes(const cgltf_data&, Model&);
std::string importScene(const cgltf_data&, Model&);
std::string importAnimations(const cgltf_data&, Model&);
} // namespace BlenderSupport::Detail
