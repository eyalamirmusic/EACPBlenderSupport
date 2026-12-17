#pragma once

#include "MaterialMaps.h"

#include <BlenderSupport/Maths/UvTransform.h>
#include <BlenderSupport/Model/Model.h>
#include <BlenderSupport/Scene/PunctualLights.h>
#include <eacp/GPU/GPU.h>

#include <optional>

namespace BlenderSupport::Render
{
namespace GPU = eacp::GPU;

struct GpuVertex
{
    Vec3 position;
    Vec3 normal;
    Vec4 tangent;
    Vec2 uv0;
    Vec2 uv1;
    Vec4 colour {1.f, 1.f, 1.f, 1.f};
    GPU::UInt16x4 joints;
    Vec4 weights;
};

// One morph target's deltas for one vertex, as PbrShader reads them: record
// (vertex x targetCount + target) x 3 + k of the primitive's delta buffer is
// the position (k = 0), normal (1) and tangent (2) delta in xyz.
struct GpuMorphDelta
{
    Vec4 position;
    Vec4 normal;
    Vec4 tangent;
};

struct GpuPrimitive
{
    std::optional<GPU::Buffer> vertexBuffer;
    std::optional<GPU::Buffer> indexBuffer;
    std::optional<GPU::Buffer> morphDeltaBuffer;
    int vertexCount = 0;
    int indexCount = 0;
    GPU::IndexFormat indexFormat = GPU::IndexFormat::UInt32;
    GPU::PrimitiveTopology topology = GPU::PrimitiveTopology::Triangles;
    int materialIndex = -1;
    Bounds bounds;
    bool skinned = false;
    int jointCount = 0;
    int morphTargetCount = 0;

    bool hasMorphTargets() const;
};

struct GpuMesh
{
    Vector<GpuPrimitive> primitives;
    Bounds bounds;
    Vector<float> defaultWeights;
};

struct GpuTextureSlot
{
    int texture = -1;
    int sampler = -1;
    int texCoord = 0;
    UvTransform uvTransform;

    // For a MaterialMap: its layer in the material's map array, -1 for none.
    int layer = -1;
};

// The KHR_materials_* parameters as PbrShader reads them. Each extension is
// a shader variant, on only where it changes the result.
struct GpuMaterialExtensions
{
    float ior = 1.5f;

    bool specular = false;
    float specularFactor = 1.f;
    Vec3 specularColourFactor {1.f, 1.f, 1.f};

    float clearcoatFactor = 0.f;
    float clearcoatRoughness = 0.f;
    float clearcoatNormalScale = 1.f;

    float transmissionFactor = 0.f;

    bool volume = false;
    float thicknessFactor = 0.f;

    // 0 when light does not fade inside the volume.
    float attenuationDistance = 0.f;
    Vec3 attenuationColour {1.f, 1.f, 1.f};

    Array<GpuTextureSlot, materialMapCount> maps;

    // The material's array in GpuModel::materialMaps, -1 when it has no maps.
    int mapArray = -1;

    bool hasClearcoat() const { return clearcoatFactor > 0.f; }
    bool hasTransmission() const { return transmissionFactor > 0.f; }
    bool hasVolume() const { return hasTransmission() && volume; }
};

struct GpuMaterial
{
    Vec4 baseColourFactor {1.f, 1.f, 1.f, 1.f};
    GpuTextureSlot baseColour;
    GpuTextureSlot metallicRoughness;
    GpuTextureSlot normal;
    GpuTextureSlot occlusion;
    GpuTextureSlot emissive;
    Vec3 emissiveFactor;
    float metallicFactor = 1.f;
    float roughnessFactor = 1.f;
    float normalScale = 1.f;
    float occlusionStrength = 1.f;
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    bool unlit = false;
    GpuMaterialExtensions extensions;
};

// One EXT_mesh_gpu_instancing instance as the shaders read it per instance:
// the columns of its matrix relative to the node, and of that matrix's
// inverse transpose in xyz. The node's own matrices stay uniforms, so a node
// that animates moves its instances without touching their buffer.
struct GpuInstanceTransform
{
    Vec4 model0;
    Vec4 model1;
    Vec4 model2;
    Vec4 model3;
    Vec4 normal0;
    Vec4 normal1;
    Vec4 normal2;

    static GpuInstanceTransform of(const Mat4& instanceMatrix);
};

// The per-instance vertex buffer slot of PbrShader and ShadowCasterShader.
constexpr auto instanceBufferSlot = 1;

// Instances of one node that share a handedness, so one instanced draw with
// one front face draws them all.
struct InstanceBatch
{
    // The batch's GpuInstanceTransforms: an index into
    // GpuModel::instanceBuffers.
    int transforms = -1;
    Vector<Mat4> matrices;
    bool mirrored = false;

    int count() const;
};

struct DrawInstance
{
    int nodeIndex = -1;
    int meshIndex = -1;
    int skinIndex = -1;
    Mat4 worldMatrix;
    Mat4 normalMatrix;
    bool mirrored = false;
    Vector<float> morphWeights;

    // An EXT_mesh_gpu_instancing node's instances relative to it, split into
    // a batch of the instances that keep its handedness and one of those that
    // mirror it; empty for a node drawn once.
    Vector<InstanceBatch> instanceBatches;

    // For a skinned node, the joint palette of the file's rest pose relative
    // to this node (see ModelDeformation::skinPalettes), padded with
    // identities to cover every joint index its primitives use.
    Vector<Mat4> restPalette;

    bool isSkinned() const;
    bool isInstanced() const;
    int instanceCount() const;
};

struct GpuModel
{
    Vector<GpuMesh> meshes;
    Vector<GpuMaterial> materials;
    Vector<GPU::Texture> textures;
    Vector<GPU::Sampler> samplers;
    std::optional<GPU::Texture> fallbackWhiteTexture;
    std::optional<GPU::Texture> fallbackWhiteCube;
    Vector<GPU::Texture> materialMaps;
    std::optional<GPU::Texture> fallbackMaterialMaps;
    GPU::Sampler defaultSampler;
    Vector<DrawInstance> instances;
    Bounds bounds;
    Vector<PunctualLight> lights;
    std::optional<GPU::Buffer> lightBuffer;
    bool usesDefaultLightRig = false;

    // Bound to the joint and morph buffers of draws that read neither.
    std::optional<GPU::Buffer> fallbackStorageBuffer;

    // Every InstanceBatch's transforms, and one identity GpuInstanceTransform
    // bound to the instance slot of draws that are not instanced.
    Vector<GPU::Buffer> instanceBuffers;
    std::optional<GPU::Buffer> identityInstanceBuffer;

    static GpuModel upload(const Model& model);
    bool isValid() const;
};

bool hasTexture(const GpuModel& model, const GpuTextureSlot& slot);

// The slot's sampler, or the model's default where the slot names none.
const GPU::Sampler& samplerFor(const GpuModel& model, const GpuTextureSlot& slot);

// Points the program's instance slot at the batch's transforms, or at the
// model's identity transform for a single draw (batch null).
void setInstanceTransforms(GPU::ShaderProgram& program,
                           const GpuModel& model,
                           const InstanceBatch* batch);

// Draws a primitive bound with its program's instances (see
// setInstanceTransforms): instanced for a batch, a plain draw otherwise.
void drawPrimitive(GPU::RenderPass& pass,
                   GPU::ShaderProgram& program,
                   const GpuPrimitive& primitive,
                   const InstanceBatch* batch);
} // namespace BlenderSupport::Render
