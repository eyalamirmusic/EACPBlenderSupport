#include "ModelFormat.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace BlenderSupport
{
namespace
{
std::string lowercaseExtension(const std::filesystem::path& path)
{
    auto extension = path.extension().string();

    std::ranges::transform(extension,
                           extension.begin(),
                           [](unsigned char c)
                           { return static_cast<char>(std::tolower(c)); });

    return extension;
}
} // namespace

ModelFormat formatFromPath(const std::filesystem::path& path)
{
    auto extension = lowercaseExtension(path);

    if (extension == ".gltf")
        return ModelFormat::GLTF;

    if (extension == ".glb")
        return ModelFormat::GLB;

    return ModelFormat::Unknown;
}
} // namespace BlenderSupport
