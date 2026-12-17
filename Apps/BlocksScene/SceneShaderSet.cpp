#include "SceneSurfaceProgram.h"

#include <BlenderSupportBlocks/Program/BlockVariants.h>

#include <eacp/GPU/Codegen/ShaderSets.h>

// How a game precompiles a program composed from the blocks: one blob on
// Metal and SPIR-V whatever the knobs, and on D3D12 one per pairing it may
// draw with, listed by makeBlockVariants. The blocks' own programs (the
// casters, the sky) come precompiled with blender-support-blocks.
EACP_SHADER_SET()
{
    using namespace BlenderSupport::Blocks;

    visitWithOverrides<BlocksSceneDemo::SceneSurfaceProgram>(
        makeBlockVariants(listAllShadowFilters(), listAllToneCurves()));
}
