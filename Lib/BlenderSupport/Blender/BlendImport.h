#pragma once

#include "../Import/GltfImporter.h"
#include "BlenderLocator.h"

#include <eacp/Core/Process/Process.h>
#include <eacp/Core/Threads/Async.h>

#include <string_view>

namespace BlenderSupport
{
// What export_gltf.py writes (its CompactExport). The defaults are the full
// float32 export; the rest leave attributes out or pack the .glb smaller.
struct BlendExportSettings
{
    bool tangents = true;
    bool textureCoordinates = true;
    bool vertexColours = true;

    // KHR_mesh_quantization: integer positions (positionBits, 8 to 16) under
    // a node that scales them back, normalBits (8 or 16) normals and tangents,
    // 16-bit UVs and colours where they lie within 0 to 1.
    bool quantize = false;
    int positionBits = 16;
    int normalBits = 8;

    // EXT_meshopt_compression, through the meshoptimizer Blender 5 ships.
    bool meshopt = false;
};

struct BlendImportOptions
{
    BlenderSearch blender;
    bool selectedOnly = false;
    BlendExportSettings exportSettings;
    MeshProcessing meshes;
};

// Tools/blender/export_gltf.py, built into the library, so a .blend exports
// with the same pinned settings wherever the program runs from.
std::string_view exportScriptSource();

// The script's options after "--" and the output, for settings that differ
// from the defaults.
eacp::Vector<std::string> exportScriptArguments(const BlendExportSettings& settings);

// blender -b --factory-startup <blend> --python <script> -- <output> [options]
eacp::Processes::ProcessOptions
    blendExportCommand(const FilePath& blender,
                       const FilePath& blend,
                       const FilePath& script,
                       const FilePath& output,
                       bool selectedOnly = false,
                       const BlendExportSettings& settings = {});

// Exports a .blend to a temporary .glb through a headless Blender and imports
// that. importBlend blocks for as long as Blender runs; importBlendAsync
// resolves on the main thread.
ImportResult importBlend(const FilePath& blend,
                         const BlendImportOptions& options = {});

eacp::Threads::Async<ImportResult>
    importBlendAsync(const FilePath& blend, const BlendImportOptions& options = {});
} // namespace BlenderSupport
