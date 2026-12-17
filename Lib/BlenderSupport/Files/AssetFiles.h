#pragma once

#include "../Common.h"

#include <optional>
#include <string>

namespace BlenderSupport
{
// A file the importers open: .glb, .gltf, .obj or .blend.
bool isModelFile(const FilePath& path);

// An equirectangular .hdr environment.
bool isEnvironmentFile(const FilePath& path);

Vector<FilePath> toFilePaths(const Vector<std::string>& paths);

// Dropped, picked or command-line files sorted by what they are, each list in
// the order given; anything else is left out.
struct AssetFiles
{
    Vector<FilePath> models;
    Vector<FilePath> environments;

    bool empty() const;
    std::optional<FilePath> firstModel() const;
    std::optional<FilePath> firstEnvironment() const;
};

AssetFiles sortAssetFiles(const Vector<FilePath>& paths);
AssetFiles sortAssetFiles(const Vector<std::string>& paths);

// What a file picker offers. A .gltf's buffers and images (and an .obj's
// .mtl) are companions: a page reads only the files it is handed, so they are
// picked with the model.
struct PickableFiles
{
    bool gltf = true;
    bool obj = true;
    bool blend = true;
    bool environments = true;
    bool companions = true;
};

// The extensions, without dots, for Apps::FilePickerOptions.
Vector<std::string> pickerExtensions(const PickableFiles& kinds = {});
} // namespace BlenderSupport
