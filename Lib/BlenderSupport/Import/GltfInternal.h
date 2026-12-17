#pragma once

#include "GltfImporter.h"

#include <cgltf.h>

namespace BlenderSupport::Detail
{
Vector<std::uint8_t> loadUri(const char* uri, const FilePath& directory);

// A buffer EXT/KHR_meshopt_compression marks as a fallback holds no data a
// decoder needs: the importer gives it zeroed storage of its byteLength and
// decodeMeshopt() fills each compressed view's range of it.
bool isMeshoptFallback(const cgltf_buffer&);
std::string decodeMeshopt(const cgltf_data&);

std::string importMaterials(const cgltf_data&, Model&, const FilePath& directory);
std::string importMeshes(const cgltf_data&, Model&);
std::string importScene(const cgltf_data&, Model&);
std::string importAnimations(const cgltf_data&, Model&);
std::string importLevelsOfDetail(const cgltf_data&, Model&);

template <typename T>
int indexOf(const T* item, const T* array)
{
    return item ? static_cast<int>(item - array) : -1;
}
} // namespace BlenderSupport::Detail
