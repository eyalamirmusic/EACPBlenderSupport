#pragma once

#include "../Geometry/MeshProcessing.h"
#include "../Model/Model.h"

#include <optional>

namespace BlenderSupport
{
struct ImportResult
{
    std::optional<Model> model;
    std::string error;
};

ImportResult importGltf(const FilePath& file, const MeshProcessing& processing = {});
ImportResult importGltf(Span<const std::uint8_t> bytes,
                        const FilePath& directory = {},
                        const MeshProcessing& processing = {});
} // namespace BlenderSupport
