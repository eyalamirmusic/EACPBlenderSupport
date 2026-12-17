#pragma once

#include "GpuModel.h"
#include "PbrEnvironment.h"

#include <BlenderSupport/Scene/PunctualLights.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
struct PbrShader;
class SceneColourPyramid;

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
    bool skinning = false;
    bool morphTargets = false;
    bool shadows = false;
    bool instances = false;
    bool specularExtension = false;
    bool clearcoat = false;
    bool transmission = false;
    bool volume = false;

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
                  const GpuMaterial& material,
                  int morphTargetCount = 0);

// The joint palette a skinned draw reads; any other draw binds the model's
// fallback buffer.
void bindJointMatrices(PbrShader& shader, const GPU::BufferRange& palette);
void bindNoJointMatrices(PbrShader& shader, const GpuModel& model);

// The primitive's morph deltas and its largest weights. A primitive without
// targets binds the fallback buffer and zero weights.
void bindMorphTargets(PbrShader& shader,
                      const GpuModel& model,
                      const GpuPrimitive& primitive,
                      Span<const float> weights);
void bindLights(PbrShader& shader, const GpuModel& model);

// The copy of the opaque scene transmissive draws see through; without one
// (null, or a pyramid not built) they see the environment instead.
void bindSceneColour(PbrShader& shader,
                     const GpuModel& model,
                     const SceneColourPyramid* scene);
void bindEnvironment(PbrShader& shader,
                     const GpuModel& model,
                     const PbrEnvironment& environment);

GPU::Buffer makeLightBuffer(GPU::Device& device,
                            const Vector<PunctualLight>& lights);
} // namespace BlenderSupport::Render
