#pragma once

#include <BlenderSupport/Lighting/HdrImage.h>
#include <BlenderSupport/Lighting/SphericalHarmonics.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
namespace GPU = eacp::GPU;

struct EnvironmentSettings
{
    int cubeSize = 512;
    int specularSize = 256;
    int specularLevels = 6;
    int specularSampleCount = 128;
    int brdfLutSize = 128;
    int brdfLutSampleCount = 512;

    // False box-filters the environment cube's levels with the renderer's own
    // passes (CubeDownsampleShader) instead of generateMipmaps, the path a
    // device without GPU mip generation for RGBA16Float (the web) always takes.
    bool useGpuMipGeneration = true;
};

// Image-based lighting from one equirectangular radiance map.
//
// What a PBR shader binds:
//   specularCube()  RGBA16Float cube, GGX-prefiltered: level m holds perceptual
//                   roughness m / specularMaxLevel(), so sample it with
//                   sampleLevel(cube, cubeSampler(), reflect(-v, n),
//                               roughness * specularMaxLevel()).
//   brdfLut()       RG16Float 2D, sampled with lutSampler() at
//                   (n . v, roughness), the texel's (x, y) giving
//                   specular = F0 * x + F90 * y (F90 is 1 for glTF).
//   irradiance()    nine Vec4: diffuse light for an albedo of one, already
//                   divided by pi (evaluateIrradianceSH in ShIrradiance.h), so
//                   diffuse = albedo * that.
//   environmentCube()  the unfiltered RGBA16Float cube with a full mip chain,
//                   generated on the GPU where the device can, else
//                   box-filtered level by level in render passes: the sky,
//                   and mirror reflections.
//
// Every cube is in glTF's frame (Y up), faces +X, -X, +Y, -Y, +Z, -Z; the
// equirect mapping is Directions.h's, the one Blender's world texture uses.
// Values are linear radiance, unscaled: exposure and intensity are the
// renderer's.
//
// The GPU work runs on a frame: call bake(frame) with no pass open, before the
// passes that sample it. It records once; later calls do nothing.
class EnvironmentLighting
{
public:
    static EnvironmentLighting fromHdr(const HdrImage& equirect,
                                       const EnvironmentSettings& settings = {});

    // A colourless studio (makeNeutralEnvironment) for files without one.
    static EnvironmentLighting neutral(const EnvironmentSettings& settings = {});

    EnvironmentLighting(EnvironmentLighting&&) noexcept;
    EnvironmentLighting& operator=(EnvironmentLighting&&) noexcept;
    ~EnvironmentLighting();

    // False without a device or when a texture could not be created.
    bool isValid() const;

    void bake(GPU::Frame& frame);
    bool isBaked() const;

    const GPU::Texture& environmentCube() const;
    const GPU::Texture& specularCube() const;
    const GPU::Texture& brdfLut() const;

    // Linear min, mag and mip, clamped: for both cubes.
    const GPU::Sampler& cubeSampler() const;

    // Linear, clamped, no mips: for the BRDF table.
    const GPU::Sampler& lutSampler() const;

    const IrradianceSH& irradiance() const;
    const RadianceSH& radiance() const;

    float specularMaxLevel() const;
    float environmentMaxLevel() const;

private:
    struct State;

    explicit EnvironmentLighting(OwningPointer<State> stateToUse);

    OwningPointer<State> state;
};
} // namespace BlenderSupport::Render
