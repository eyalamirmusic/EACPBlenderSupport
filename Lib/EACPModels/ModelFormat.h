#pragma once

#include "Common.h"

namespace EACPModels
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
} // namespace EACPModels
