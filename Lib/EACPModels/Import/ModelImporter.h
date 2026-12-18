#pragma once

#include "../Blender/BlendImport.h"

namespace EACPModels
{
// Imports any format formatFromPath knows: glTF, OBJ, or a .blend through
// Blender, which blocks while Blender runs.
ImportResult importModel(const FilePath& file,
                         const BlendImportOptions& blendOptions = {});
} // namespace EACPModels
