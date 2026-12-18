#pragma once

#include "../Common.h"

#include <optional>
#include <string>
#include <string_view>

namespace EACPModels
{
// Names the Blender executable (or, on macOS, Blender.app) to use.
inline constexpr std::string_view blenderPathVariable = "EACP_MODELS_BLENDER";

// Where findBlender looks, in this order: explicitPath, then the
// EACP_MODELS_BLENDER variable, then `blender` on PATH, then the places the
// official installers use. A path that is given but missing is not found: it
// never falls through to a Blender the caller did not ask for.
struct BlenderSearch
{
    FilePath explicitPath;
    bool useEnvironment = true;
    bool useSearchPath = true;
    bool useStandardLocations = true;
};

std::optional<FilePath> findBlender(const BlenderSearch& search = {});

// The installer locations for this platform, newest version first.
Vector<FilePath> standardBlenderLocations();

std::string blenderNotFoundMessage(const BlenderSearch& search = {});
} // namespace EACPModels
