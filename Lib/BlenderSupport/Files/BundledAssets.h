#pragma once

#include "../Common.h"
#include "../Import/GltfImporter.h"

#include <cstdint>
#include <optional>
#include <string>

namespace BlenderSupport
{
// The ResEmbed category blender_bundle_assets (CMake/BundleAssets.cmake)
// embeds files under.
inline constexpr auto bundledAssetCategory = "BlenderBundledAssets";

// Where bundledAssetFile writes: BundledAssets in the app's cache directory.
FilePath bundledAssetDirectory();

// The bytes of a file the app carries inside itself, read where they lie, with
// nothing written: they stay valid for as long as the program runs. name is
// the file's name without folders. Empty when the app carries no such file.
std::optional<Span<const std::uint8_t>>
    bundledAssetBytes(const std::string& name,
                      const std::string& category = bundledAssetCategory);

// A bundled .glb (or a self-contained .gltf) imported straight from its bytes.
// With no folder beside it, a .gltf that names other files cannot find them:
// bundle such a model as a .glb, or write it out with bundledAssetFile.
ImportResult importBundledGltf(const std::string& name,
                               const MeshProcessing& processing = {},
                               const std::string& category = bundledAssetCategory);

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
