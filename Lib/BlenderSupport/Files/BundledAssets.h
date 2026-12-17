#pragma once

#include "../Common.h"

#include <optional>
#include <string>

namespace BlenderSupport
{
// The ResEmbed category blender_bundle_assets (CMake/BundleAssets.cmake)
// embeds files under.
inline constexpr auto bundledAssetCategory = "BlenderBundledAssets";

// Where bundledAssetFile writes: BundledAssets in the app's cache directory.
FilePath bundledAssetDirectory();

// A file the app carries inside itself, written out so it opens like any
// other: what iOS and Android need, where an app starts with no path to a file
// and no source tree beside it. name is the file's name without folders.
// Empty when the app carries no such file or it cannot be written.
std::optional<FilePath> bundledAssetFile(const std::string& name);
std::optional<FilePath>
    bundledAssetFile(const std::string& name,
                     const FilePath& directory,
                     const std::string& category = bundledAssetCategory);
} // namespace BlenderSupport
