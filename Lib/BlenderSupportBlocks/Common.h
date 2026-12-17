#pragma once

#include <BlenderSupport/Common.h>
#include <BlenderSupport/Maths/Bounds.h>

#include <eacp/GPU/GPU.h>

// The building blocks a game assembles its own renderer from: each header is
// usable alone, draws into a pass the game opened, and owns no pass of its own
// beyond the shadow map's. Nothing here depends on blender-support-render.
namespace BlenderSupport::Blocks
{
namespace GPU = eacp::GPU;
} // namespace BlenderSupport::Blocks
