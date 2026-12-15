#pragma once

#include <filesystem>

namespace BlenderSupport
{
enum class ModelFormat
{
    Unknown,
    GLTF,
    GLB
};

ModelFormat formatFromPath(const std::filesystem::path& path);
} // namespace BlenderSupport
