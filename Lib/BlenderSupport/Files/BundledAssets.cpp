#include "BundledAssets.h"

#include <eacp/Core/Utils/Files.h>

#include <ResEmbed/ResEmbed.h>

#include <exception>

namespace BlenderSupport
{
FilePath bundledAssetDirectory()
{
    return FilePath::appCacheDirectory() / "BundledAssets";
}

std::optional<Span<const std::uint8_t>>
    bundledAssetBytes(const std::string& name, const std::string& category)
{
    auto data = ResEmbed::get(name, category);

    if (!data)
        return std::nullopt;

    return Span<const std::uint8_t> {data.data(), data.size()};
}

ImportResult importBundledGltf(const std::string& name,
                               const MeshProcessing& processing,
                               const std::string& category)
{
    auto bytes = bundledAssetBytes(name, category);

    if (!bytes)
        return {std::nullopt, "No bundled asset named " + name};

    return importGltf(*bytes, {}, processing);
}

std::optional<FilePath> bundledAssetFile(const std::string& name)
{
    return bundledAssetFile(name, bundledAssetDirectory());
}

std::optional<FilePath> bundledAssetFile(const std::string& name,
                                         const FilePath& directory,
                                         const std::string& category)
{
    auto bytes = bundledAssetBytes(name, category);

    if (!bytes)
        return std::nullopt;

    auto path = directory / name;

    try
    {
        eacp::Files::createDirectories(directory);
        eacp::Files::writeFile(path, *bytes);
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }

    return path;
}
} // namespace BlenderSupport
