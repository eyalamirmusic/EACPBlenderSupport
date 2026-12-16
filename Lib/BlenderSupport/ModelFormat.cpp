#include "ModelFormat.h"

namespace BlenderSupport
{
ModelFormat formatFromPath(const FilePath& path)
{
    if (path.hasExtension("gltf"))
        return ModelFormat::GLTF;
    if (path.hasExtension("glb"))
        return ModelFormat::GLB;
    return ModelFormat::Unknown;
}
} // namespace BlenderSupport
