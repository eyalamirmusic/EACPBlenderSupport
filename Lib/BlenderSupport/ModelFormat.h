#pragma once

#include "Common.h"

namespace BlenderSupport
{
enum class ModelFormat
{
    Unknown,
    GLTF,
    GLB,
    OBJ,
    Blend
};

ModelFormat formatFromPath(const FilePath& path);

bool isGltfFormat(ModelFormat format);
} // namespace BlenderSupport
