#include "ModelFormat.h"

namespace BlenderSupport
{
ModelFormat formatFromPath(const FilePath& path)
{
    if (path.hasExtension("gltf"))
        return ModelFormat::GLTF;
    if (path.hasExtension("glb"))
        return ModelFormat::GLB;
    if (path.hasExtension("obj"))
        return ModelFormat::OBJ;
    if (path.hasExtension("blend"))
        return ModelFormat::Blend;
    return ModelFormat::Unknown;
}

bool isGltfFormat(ModelFormat format)
{
    return format == ModelFormat::GLTF || format == ModelFormat::GLB;
}
} // namespace BlenderSupport
