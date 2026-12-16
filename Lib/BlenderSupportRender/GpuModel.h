#pragma once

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
};

struct GpuPrimitive
{
    std::optional<GPU::Buffer> vertexBuffer;
    std::optional<GPU::Buffer> indexBuffer;
    int vertexCount = 0;
    int indexCount = 0;
    GPU::IndexFormat indexFormat = GPU::IndexFormat::UInt32;
    GPU::PrimitiveTopology topology = GPU::PrimitiveTopology::Triangles;
    int materialIndex = -1;
    Bounds bounds;
};

struct GpuMesh
{
    Vector<GpuPrimitive> primitives;
    Bounds bounds;
};

struct GpuTextureSlot
{
    int texture = -1;
    int sampler = -1;
    int texCoord = 0;
    UvTransform uvTransform;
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
};

struct DrawInstance
{
    int meshIndex = -1;
    Mat4 worldMatrix;
    Mat4 normalMatrix;
    bool mirrored = false;
};

struct GpuModel
{
    Vector<GpuMesh> meshes;
    Vector<GpuMaterial> materials;
    Vector<GPU::Texture> textures;
    Vector<GPU::Sampler> samplers;
    std::optional<GPU::Texture> fallbackWhiteTexture;
    std::optional<GPU::Texture> fallbackWhiteCube;
    GPU::Sampler defaultSampler;
    Vector<DrawInstance> instances;
    Bounds bounds;
    Vector<PunctualLight> lights;
    std::optional<GPU::Buffer> lightBuffer;
    bool usesDefaultLightRig = false;

    static GpuModel upload(const Model& model);
    bool isValid() const;
};
} // namespace BlenderSupport::Render
