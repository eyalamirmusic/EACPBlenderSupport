#include "GpuModel.h"

#include <cmath>
#include <cstdint>
#include <utility>

namespace BlenderSupport::Render
{
namespace
{
GPU::SamplerAddressMode toAddressMode(Wrap wrap)
{
    switch (wrap)
    {
        case Wrap::Repeat:
            return GPU::SamplerAddressMode::Repeat;
        case Wrap::MirroredRepeat:
            return GPU::SamplerAddressMode::MirrorRepeat;
        case Wrap::ClampToEdge:
            return GPU::SamplerAddressMode::ClampToEdge;
    }

    return GPU::SamplerAddressMode::Repeat;
}

GPU::SamplerFilter toFilter(Filter filter)
{
    switch (filter)
    {
        case Filter::Nearest:
            return GPU::SamplerFilter::Nearest;
        case Filter::Linear:
            return GPU::SamplerFilter::Linear;
    }

    return GPU::SamplerFilter::Linear;
}

GPU::SamplerMipFilter toMipFilter(MipFilter filter)
{
    switch (filter)
    {
        case MipFilter::Disabled:
            return GPU::SamplerMipFilter::None;
        case MipFilter::Nearest:
            return GPU::SamplerMipFilter::Nearest;
        case MipFilter::Linear:
            return GPU::SamplerMipFilter::Linear;
    }

    return GPU::SamplerMipFilter::Linear;
}

GPU::PrimitiveTopology toTopology(Topology topology)
{
    switch (topology)
    {
        case Topology::Points:
            return GPU::PrimitiveTopology::Points;
        case Topology::Lines:
            return GPU::PrimitiveTopology::Lines;
        case Topology::Triangles:
            return GPU::PrimitiveTopology::Triangles;
    }

    return GPU::PrimitiveTopology::Triangles;
}

void markSrgbSlot(Vector<std::uint8_t>& srgbFlags, const TextureSlot& slot)
{
    if (slot.srgb && slot.textureIndex >= 0 && slot.textureIndex < srgbFlags.size())
    {
        srgbFlags[slot.textureIndex] = 1;
    }
}

Vector<std::uint8_t> collectSrgbTextures(const Model& model)
{
    auto flags = Vector<std::uint8_t> {};
    flags.resize(model.textures.size(), 0);

    for (const auto& material: model.materials)
    {
        markSrgbSlot(flags, material.baseColourTexture);
        markSrgbSlot(flags, material.metallicRoughnessTexture);
        markSrgbSlot(flags, material.normalTexture);
        markSrgbSlot(flags, material.occlusionTexture);
        markSrgbSlot(flags, material.emissiveTexture);
    }

    return flags;
}

GPU::Texture makeFallbackWhiteTexture(GPU::Device& device)
{
    auto desc = GPU::TextureDescriptor {};
    desc.width = 1;
    desc.height = 1;
    desc.format = GPU::TextureFormat::RGBA8Unorm;
    const auto pixel = Array<std::uint8_t, 4> {255, 255, 255, 255};
    return device.makeTexture(desc, pixel.data());
}

GPU::Sampler makeDefaultSampler(GPU::Device& device)
{
    auto desc = GPU::SamplerDescriptor {};
    desc.addressU = GPU::SamplerAddressMode::Repeat;
    desc.addressV = GPU::SamplerAddressMode::Repeat;
    desc.addressW = GPU::SamplerAddressMode::Repeat;
    desc.minFilter = GPU::SamplerFilter::Linear;
    desc.magFilter = GPU::SamplerFilter::Linear;
    desc.mipFilter = GPU::SamplerMipFilter::Linear;
    return device.makeSampler(desc);
}

void uploadSamplers(GPU::Device& device, const Model& model, GpuModel& result)
{
    result.samplers.reserve(model.samplers.size());

    for (const auto& sampler: model.samplers)
    {
        auto desc = GPU::SamplerDescriptor {};
        desc.addressU = toAddressMode(sampler.wrapS);
        desc.addressV = toAddressMode(sampler.wrapT);
        desc.addressW = GPU::SamplerAddressMode::Repeat;
        desc.minFilter = toFilter(sampler.minFilter);
        desc.magFilter = toFilter(sampler.magFilter);
        desc.mipFilter = toMipFilter(sampler.mipFilter);
        result.samplers.add(device.makeSampler(desc));
    }
}

void uploadTextures(GPU::Device& device, const Model& model, GpuModel& result)
{
    auto srgbFlags = collectSrgbTextures(model);
    result.textures.reserve(model.textures.size());

    for (int i = 0; i < model.textures.size(); ++i)
    {
        const auto& texRef = model.textures[i];
        auto validImage =
            texRef.imageIndex >= 0 && texRef.imageIndex < model.images.size();

        if (!validImage)
        {
            result.textures.add(
                device.makeTexture(GPU::TextureDescriptor {}, nullptr));
            continue;
        }

        const auto& image = model.images[texRef.imageIndex];
        auto expectedBytes =
            static_cast<std::int64_t>(image.width) * image.height * 4;

        if (image.width <= 0 || image.height <= 0
            || static_cast<std::int64_t>(image.rgba.size()) < expectedBytes)
        {
            result.textures.add(
                device.makeTexture(GPU::TextureDescriptor {}, nullptr));
            continue;
        }

        auto desc = GPU::TextureDescriptor {};
        desc.width = image.width;
        desc.height = image.height;
        desc.mipmapped = true;
        desc.format = srgbFlags[i] != 0 ? GPU::TextureFormat::RGBA8UnormSrgb
                                        : GPU::TextureFormat::RGBA8Unorm;
        result.textures.add(device.makeTexture(desc, image.rgba.data()));
    }
}

void convertMaterials(const Model& model, GpuModel& result)
{
    result.materials.reserve(model.materials.size());

    for (const auto& material: model.materials)
    {
        auto gpuMat = GpuMaterial {};
        gpuMat.baseColourFactor = material.baseColourFactor;
        gpuMat.baseColourTexture = material.baseColourTexture.textureIndex;
        gpuMat.baseColourTexCoord = material.baseColourTexture.texCoord;

        if (gpuMat.baseColourTexture >= 0
            && gpuMat.baseColourTexture < model.textures.size())
        {
            gpuMat.baseColourSampler =
                model.textures[gpuMat.baseColourTexture].samplerIndex;
        }

        gpuMat.emissiveFactor = material.emissiveFactor * material.emissiveStrength;
        gpuMat.metallicFactor = material.metallicFactor;
        gpuMat.roughnessFactor = material.roughnessFactor;
        gpuMat.alphaMode = material.alphaMode;
        gpuMat.alphaCutoff = material.alphaCutoff;
        gpuMat.doubleSided = material.doubleSided;
        gpuMat.unlit = material.unlit;
        result.materials.add(gpuMat);
    }
}

GpuPrimitive uploadPrimitive(GPU::Device& device, const Primitive& primitive)
{
    auto gpuPrim = GpuPrimitive {};
    gpuPrim.topology = toTopology(primitive.topology);
    gpuPrim.materialIndex = primitive.materialIndex;
    gpuPrim.bounds = primitive.bounds;

    if (primitive.vertices.empty())
        return gpuPrim;

    auto vertices = Vector<GpuVertex> {};
    vertices.reserve(primitive.vertices.size());

    for (const auto& v: primitive.vertices)
    {
        auto gv = GpuVertex {};
        gv.position = v.position;
        gv.normal = v.normal;
        gv.tangent = v.tangent;
        gv.uv0 = v.uv0;
        gv.uv1 = v.uv1;
        gv.colour = v.colour;
        vertices.add(gv);
    }

    gpuPrim.vertexBuffer.emplace(
        device.makeBuffer(vertices, GPU::BufferUsage::Vertex));
    gpuPrim.vertexCount = static_cast<int>(vertices.size());

    if (!primitive.indices.empty())
    {
        if (primitive.vertices.size() <= 65535)
        {
            auto indices16 = Vector<std::uint16_t> {};
            indices16.reserve(primitive.indices.size());

            for (auto idx: primitive.indices)
                indices16.add(static_cast<std::uint16_t>(idx));

            gpuPrim.indexFormat = GPU::IndexFormat::UInt16;
            gpuPrim.indexBuffer.emplace(
                device.makeBuffer(indices16, GPU::BufferUsage::Index));
        }
        else
        {
            gpuPrim.indexFormat = GPU::IndexFormat::UInt32;
            gpuPrim.indexBuffer.emplace(
                device.makeBuffer(primitive.indices, GPU::BufferUsage::Index));
        }

        gpuPrim.indexCount = static_cast<int>(primitive.indices.size());
    }

    return gpuPrim;
}

void uploadMeshes(GPU::Device& device, const Model& model, GpuModel& result)
{
    result.meshes.reserve(model.meshes.size());

    for (const auto& mesh: model.meshes)
    {
        auto gpuMesh = GpuMesh {};
        gpuMesh.bounds = mesh.bounds;
        gpuMesh.primitives.reserve(mesh.primitives.size());

        for (const auto& primitive: mesh.primitives)
            gpuMesh.primitives.add(uploadPrimitive(device, primitive));

        result.meshes.add(std::move(gpuMesh));
    }
}

Mat4 safeNormalMatrix(const Mat4& worldMatrix, float det)
{
    if (std::abs(det) < 1e-8f)
        return Mat4 {};

    return worldMatrix.inverted().transposed();
}

void collectDrawInstances(const Model& model, GpuModel& result)
{
    struct Visit
    {
        int nodeIndex = -1;
        Mat4 parentWorld;
    };

    auto stack = Vector<Visit> {};

    if (model.defaultScene >= 0 && model.defaultScene < model.scenes.size())
    {
        for (auto root: model.scenes[model.defaultScene].roots)
            stack.add(Visit {root, {}});
    }
    else if (!model.scenes.empty())
    {
        for (auto root: model.scenes[0].roots)
            stack.add(Visit {root, {}});
    }
    else
    {
        for (int i = 0; i < model.nodes.size(); ++i)
        {
            if (model.nodes[i].parent == -1)
                stack.add(Visit {i, {}});
        }
    }

    auto visited = Vector<std::uint8_t> {};
    visited.resize(model.nodes.size(), 0);

    while (!stack.empty())
    {
        auto current = stack.back();
        stack.pop_back();

        if (current.nodeIndex < 0 || current.nodeIndex >= model.nodes.size())
            continue;

        if (visited[current.nodeIndex] != 0)
            continue;

        visited[current.nodeIndex] = 1;

        const auto& node = model.nodes[current.nodeIndex];
        auto localMatrix = Mat4::fromTRS(
            node.local.translation, node.local.rotation, node.local.scale);
        auto worldMatrix = current.parentWorld * localMatrix;

        if (node.meshIndex >= 0 && node.meshIndex < result.meshes.size())
        {
            auto det = worldMatrix.linearDeterminant();
            auto instance = DrawInstance {};
            instance.meshIndex = node.meshIndex;
            instance.worldMatrix = worldMatrix;
            instance.normalMatrix = safeNormalMatrix(worldMatrix, det);
            instance.mirrored = det < 0.f;
            result.instances.add(instance);
            result.bounds.include(
                result.meshes[node.meshIndex].bounds.transformed(worldMatrix));
        }

        for (auto child: node.children)
            stack.add(Visit {child, worldMatrix});
    }

    if (model.nodes.empty() && !result.meshes.empty())
    {
        for (int i = 0; i < result.meshes.size(); ++i)
        {
            auto instance = DrawInstance {};
            instance.meshIndex = i;
            result.instances.add(instance);
            result.bounds.include(result.meshes[i].bounds);
        }
    }

    if (result.bounds.empty() && !model.bounds.empty())
        result.bounds = model.bounds;
}
} // namespace

GpuModel GpuModel::upload(const Model& model)
{
    auto& device = GPU::Device::shared();

    if (!device.isValid())
        return {};

    auto result = GpuModel {};
    result.fallbackWhiteTexture.emplace(makeFallbackWhiteTexture(device));
    result.defaultSampler = makeDefaultSampler(device);

    uploadSamplers(device, model, result);
    uploadTextures(device, model, result);
    convertMaterials(model, result);
    uploadMeshes(device, model, result);
    collectDrawInstances(model, result);

    return result;
}

bool GpuModel::isValid() const
{
    return fallbackWhiteTexture.has_value() && fallbackWhiteTexture->isValid()
           && defaultSampler.isValid();
}
} // namespace BlenderSupport::Render
