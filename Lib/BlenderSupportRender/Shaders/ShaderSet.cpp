#include "../Environment/IblShaders.h"
#include "../Environment/SkyShader.h"
#include "../Transmission/SceneColourKernels.h"
#include "OverlayShader.h"
#include "PbrShader.h"
#include "ShadowCasterShader.h"
#include "TonemapShader.h"

#include <eacp/GPU/Codegen/ShaderSets.h>

// Every shader the renderer draws with, compiled at build time into
// blender-support-render-shaders, not the library. Each class is visited once:
// its feature flags are override constants, which leave the source unchanged,
// so one Metal or SPIR-V blob serves every variant, specialised when its
// pipeline is built. D3D12 compiles each non-default override set from source
// at run time (eacp's GPU README, "Overrides").
EACP_SHADER_SET()
{
    using namespace BlenderSupport::Render;

    visit<PbrShader, ShadowCasterShader, TonemapShader, SkyShader>();
    visit<EquirectToCubeShader, PrefilterShader, BrdfLutShader>();
    visit<OverlayShader>();
    visit<SceneColourBaseKernel, SceneColourReduceKernel>();
}
