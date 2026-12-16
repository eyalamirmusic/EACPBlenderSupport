#pragma once

#include "GltfImporter.h"

#include <cgltf.h>

namespace BlenderSupport::Detail
{
eacp::Vector<std::uint8_t> loadUri(const char* uri,
                                   const std::filesystem::path& directory);
std::string importMaterials(const cgltf_data&,
                            Model&,
                            const std::filesystem::path& directory);
std::string importMeshes(const cgltf_data&, Model&);
std::string importScene(const cgltf_data&, Model&);
} // namespace BlenderSupport::Detail
