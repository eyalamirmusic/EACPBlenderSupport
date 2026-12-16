#pragma once

#include "../Import/GltfImporter.h"
#include "BlenderLocator.h"

#include <eacp/Core/Process/Process.h>
#include <eacp/Core/Threads/Async.h>

#include <string_view>

namespace BlenderSupport
{
struct BlendImportOptions
{
    BlenderSearch blender;
    bool selectedOnly = false;
};

// Tools/blender/export_gltf.py, built into the library, so a .blend exports
// with the same pinned settings wherever the program runs from.
std::string_view exportScriptSource();

// blender -b --factory-startup <blend> --python <script> -- <output>
eacp::Processes::ProcessOptions blendExportCommand(const FilePath& blender,
                                                   const FilePath& blend,
                                                   const FilePath& script,
                                                   const FilePath& output,
                                                   bool selectedOnly = false);

// Exports a .blend to a temporary .glb through a headless Blender and imports
// that. importBlend blocks for as long as Blender runs; importBlendAsync
// resolves on the main thread.
ImportResult importBlend(const FilePath& blend,
                         const BlendImportOptions& options = {});

eacp::Threads::Async<ImportResult>
    importBlendAsync(const FilePath& blend, const BlendImportOptions& options = {});
} // namespace BlenderSupport
