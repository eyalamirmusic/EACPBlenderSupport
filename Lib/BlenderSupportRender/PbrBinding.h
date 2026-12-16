#pragma once

#include "GpuModel.h"
#include "PbrEnvironment.h"

#include <BlenderSupport/Scene/PunctualLights.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
struct PbrShader;

// The PbrShader variant a draw needs: each flag is one of the shader's
// overrideConstant<Bool>s, so a pipeline is keyed by these plus its state.
struct PbrFeatures
{
    bool baseColourTexture = false;
    bool metallicRoughnessTexture = false;
    bool normalTexture = false;
    bool occlusionTexture = false;
    bool emissiveTexture = false;
    bool unlit = false;
    bool specularEnvironment = false;
    bool encodeForDisplay = false;

    bool operator==(const PbrFeatures&) const = default;

    GPU::OverrideValues overrides() const;
};

// Whether the shader should clamp and gamma-encode itself: true for an 8-bit
// linear target (the drawable), false for a float HDR target that a tonemap
// pass reads, or an sRGB target that encodes on write.
bool needsDisplayEncode(GPU::PixelFormat colorFormat);

PbrFeatures pbrFeaturesFor(const GpuModel& model,
                           const GpuMaterial& material,
                           const PbrEnvironment& environment,
                           GPU::PixelFormat colorFormat,
                           bool forceUnlit = false);

void bindMaterial(PbrShader& shader,
                  const GpuModel& model,
                  const GpuMaterial& material);
void bindLights(PbrShader& shader, const GpuModel& model);
void bindEnvironment(PbrShader& shader,
                     const GpuModel& model,
                     const PbrEnvironment& environment);

GPU::Buffer makeLightBuffer(GPU::Device& device,
                            const Vector<PunctualLight>& lights);
} // namespace BlenderSupport::Render
