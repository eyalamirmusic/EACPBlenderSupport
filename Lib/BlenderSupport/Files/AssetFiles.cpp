#include "AssetFiles.h"

#include "../ModelFormat.h"

namespace BlenderSupport
{
namespace
{
template <typename T>
std::optional<T> firstOf(const Vector<T>& items)
{
    if (items.empty())
        return std::nullopt;

    return items.front();
}
} // namespace

bool isModelFile(const FilePath& path)
{
    return formatFromPath(path) != ModelFormat::Unknown;
}

bool isEnvironmentFile(const FilePath& path)
{
    return path.hasExtension("hdr");
}

Vector<FilePath> toFilePaths(const Vector<std::string>& paths)
{
    auto result = Vector<FilePath> {};

    for (const auto& entry: paths)
        result.add(FilePath {entry});

    return result;
}

bool AssetFiles::empty() const
{
    return models.empty() && environments.empty();
}

std::optional<FilePath> AssetFiles::firstModel() const
{
    return firstOf(models);
}

std::optional<FilePath> AssetFiles::firstEnvironment() const
{
    return firstOf(environments);
}

AssetFiles sortAssetFiles(const Vector<FilePath>& paths)
{
    auto sorted = AssetFiles {};

    for (const auto& path: paths)
    {
        if (isModelFile(path))
            sorted.models.add(path);
        else if (isEnvironmentFile(path))
            sorted.environments.add(path);
    }

    return sorted;
}

AssetFiles sortAssetFiles(const Vector<std::string>& paths)
{
    return sortAssetFiles(toFilePaths(paths));
}

Vector<std::string> pickerExtensions(const PickableFiles& kinds)
{
    auto extensions = Vector<std::string> {};

    if (kinds.gltf)
        extensions.addFrom(Vector<std::string> {"glb", "gltf"});

    if (kinds.obj)
    {
        extensions.add("obj");

        if (kinds.companions)
            extensions.add("mtl");
    }

    if (kinds.blend)
        extensions.add("blend");

    if (kinds.environments)
        extensions.add("hdr");

    if (kinds.companions)
        extensions.addFrom(Vector<std::string> {"bin", "png", "jpg", "jpeg"});

    return extensions;
}
} // namespace BlenderSupport
