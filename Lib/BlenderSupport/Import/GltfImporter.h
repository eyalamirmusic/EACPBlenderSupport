#pragma once

#include "../Model/Model.h"

#include <filesystem>
#include <optional>
#include <span>

namespace BlenderSupport
{
struct ImportResult
{
    std::optional<Model> model;
    std::string error;
};

ImportResult importGltf(const std::filesystem::path& file);
ImportResult importGltf(std::span<const std::uint8_t> bytes,
                        const std::filesystem::path& directory = {});
} // namespace BlenderSupport
