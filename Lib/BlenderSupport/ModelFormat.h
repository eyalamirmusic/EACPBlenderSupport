#pragma once

#include "Common.h"

namespace BlenderSupport
{
enum class ModelFormat
{
    Unknown,
    GLTF,
    GLB
};

ModelFormat formatFromPath(const FilePath& path);
} // namespace BlenderSupport
