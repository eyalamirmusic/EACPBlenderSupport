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

// export_gltf.py --quantize moves a mesh into a child node that scales its
// integer positions back. This bakes that transform into the decoded float
// positions and gives the mesh back to the parent, so the model has the
// nodes of the float export; the emptied children at the end are removed.
void foldDequantizingNodes(Model&);

// cgltf copies most extras into data, but leaves a mesh's (where it looks for
// targetNames) as offsets into the JSON alone.
inline Extras readExtras(const cgltf_data& data, const cgltf_extras& extras)
{
    if (extras.data)
        return parseExtras(extras.data);

    if (data.json && extras.end_offset > extras.start_offset
        && extras.end_offset <= data.json_size)
        return parseExtras({data.json + extras.start_offset,
                            extras.end_offset - extras.start_offset});

    return {};
}

template <typename T>
int indexOf(const T* item, const T* array)
{
    return item ? static_cast<int>(item - array) : -1;
}
} // namespace BlenderSupport::Detail
