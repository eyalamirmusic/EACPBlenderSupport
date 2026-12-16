#include "ModelImporter.h"
#include "../ModelFormat.h"
#include "ObjImporter.h"

#include <eacp/Core/Utils/Format.h>

namespace BlenderSupport
{
ImportResult importModel(const FilePath& file,
                         const BlendImportOptions& blendOptions)
{
    switch (formatFromPath(file))
    {
        case ModelFormat::GLTF:
        case ModelFormat::GLB:
            return importGltf(file);
        case ModelFormat::OBJ:
            return importObj(file);
        case ModelFormat::Blend:
            return importBlend(file, blendOptions);
        case ModelFormat::Unknown:
            break;
    }

    auto result = ImportResult {};
    result.error =
        eacp::Strings::format("Unsupported model file {}", file.fileName());
    return result;
}
} // namespace BlenderSupport
