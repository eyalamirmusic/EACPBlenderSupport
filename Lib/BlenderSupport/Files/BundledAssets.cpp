#include "BundledAssets.h"

#include <eacp/Core/Utils/Files.h>

#include <ResEmbed/ResEmbed.h>

#include <cstdint>
#include <exception>

namespace BlenderSupport
{
FilePath bundledAssetDirectory()
{
    return FilePath::appCacheDirectory() / "BundledAssets";
}

std::optional<FilePath> bundledAssetFile(const std::string& name)
{
    return bundledAssetFile(name, bundledAssetDirectory());
}

std::optional<FilePath> bundledAssetFile(const std::string& name,
                                         const FilePath& directory,
                                         const std::string& category)
{
    auto data = ResEmbed::get(name, category);

    if (!data)
        return std::nullopt;

    auto path = directory / name;

    try
    {
        eacp::Files::createDirectories(directory);
        eacp::Files::writeFile(path,
                               Span<const std::uint8_t> {data.data(), data.size()});
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }

    return path;
}
} // namespace BlenderSupport
