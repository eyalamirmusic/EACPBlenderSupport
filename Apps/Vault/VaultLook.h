#pragma once

#include <EACPModels/EACPModels.h>
#include <EACPModelsRender/EACPModelsRender.h>

#include <eacp/GPU/GPU.h>

#include <string_view>

namespace VaultDemo
{
using namespace eacp;
using namespace EACPModels;
using namespace EACPModels::Render;

// How much the vault asks of the device. Full is the desktop's; Reduced is
// the web's, a phone's and a software rasterizer's: the same scene, lights
// and materials, with smaller shadow maps, a shorter bloom chain and no
// per-sample shading.
enum class VaultQuality
{
    Full,
    Reduced
};

std::string_view qualityName(VaultQuality quality);

// The tier for this platform and GPU::Device::shared().
VaultQuality qualityForThisDevice();

// Everything the renderer has that the vault uses, for the tier: temporal
// antialiasing, auto-exposure with an exposure compensation and colour
// grading for a night look, bloom round the neon and the lit panel, shadows
// (soft spot shadows from each light's radius), multiscatter specular.
// The rect light, the layered materials and the anisotropic, block-compressed
// textures come with the asset.
RenderOptions makeVaultOptions(VaultQuality quality);

// The step the ray-traced effects join: reflections on the marble and the
// vitrine, ray-traced spot shadows and ambient occlusion, light shafts under
// the spots and depth of field on the close-ups, each a RenderOptions member
// once the renderer has it, turned on here per tier (the web's reduced tier
// at quarter-resolution rays and one bounce). Nothing to turn on yet.
void enableRayTracedEffects(RenderOptions& options, VaultQuality quality);

// The same options with what carries state from one frame to the next
// (temporal antialiasing and auto-exposure) off and the exposure fixed at
// what auto-exposure settles on in the vault: what a single still, such as
// a golden image, is drawn with.
RenderOptions makeStillVaultOptions(VaultQuality quality);

// The night the vault sits in, which it has no window onto: a dim moonlit
// sky that only metal and glass reflect, the vault's own lights carrying
// the picture.
EnvironmentLighting makeVaultEnvironment(const EnvironmentSettings& settings = {});
} // namespace VaultDemo
