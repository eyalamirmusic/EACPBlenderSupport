#pragma once

#include "Environment/EnvironmentLighting.h"

#include <BlenderSupport/Common.h>
#include <BlenderSupport/Lighting/SphericalHarmonics.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
// The image-based lighting PbrShader reads for one draw.
//
// irradiance is EnvironmentLighting's IrradianceSH: the cosine convolution,
// the basis constants and 1/pi already folded in, evaluated in the shader by
// evaluateIrradianceSH (ShIrradiance.h), so a constant environment of radiance
// L is c0 = L and lights a white Lambertian surface to L.
//
// specularCube is a GGX-prefiltered cube whose level m holds perceptual
// roughness m / specularMaxLevel, sampled at roughness * specularMaxLevel
// along the world-space reflection vector. brdfLut is the split-sum table
// sampled at uv = (n . v, perceptual roughness), roughness 0 in the top row,
// .r the F0 scale and .g the bias. Without both (an environment not baked
// yet) the specular ambient comes from the SH and an analytic fit of the same
// table.
//
// intensity scales the whole environment: the SH and the prefiltered cube.
struct PbrEnvironment
{
    IrradianceSH irradiance;
    const GPU::Texture* specularCube = nullptr;
    const GPU::Texture* brdfLut = nullptr;
    float specularMaxLevel = 0.f;
    float intensity = 1.f;

    bool hasSpecular() const
    {
        return specularCube != nullptr && brdfLut != nullptr
               && specularCube->isValid() && brdfLut->isValid();
    }

    // Uniform radiance from every direction, without a specular cube.
    static PbrEnvironment constant(const Vec3& radiance)
    {
        auto environment = PbrEnvironment {};
        environment.irradiance = IrradianceSH::constant(radiance);
        return environment;
    }

    // A grey ambient for a renderer whose environment has not been baked.
    static PbrEnvironment neutral() { return constant({0.3f, 0.3f, 0.3f}); }

    static PbrEnvironment from(const EnvironmentLighting& lighting,
                               float intensity = 1.f)
    {
        if (!lighting.isValid())
            return neutral();

        auto environment = PbrEnvironment {};
        environment.irradiance = lighting.irradiance();
        environment.intensity = intensity;

        if (lighting.isBaked())
        {
            environment.specularCube = &lighting.specularCube();
            environment.brdfLut = &lighting.brdfLut();
            environment.specularMaxLevel = lighting.specularMaxLevel();
        }

        return environment;
    }
};
} // namespace BlenderSupport::Render
