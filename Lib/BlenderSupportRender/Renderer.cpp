#include "Renderer.h"

#include "Shaders/BasicLitShader.h"

#include <algorithm>
#include <utility>

namespace BlenderSupport::Render
{
namespace
{
struct DrawItem
{
    const DrawInstance* instance = nullptr;
    const GpuPrimitive* primitive = nullptr;
    const GpuMaterial* material = nullptr;
    float viewDepth = 0.f;
};

Vec3 resolvedLightDirection(const Vec3& direction)
{
    auto normalized = normalize(direction);

    if (length(normalized) < 1e-4f)
        return normalize(Vec3 {0.4f, 0.8f, 0.5f});

    return normalized;
}
} // namespace

Renderer::Renderer() = default;
Renderer::~Renderer() = default;
Renderer::Renderer(Renderer&&) noexcept = default;
Renderer& Renderer::operator=(Renderer&&) noexcept = default;

BasicLitShader& Renderer::shaderFor(const PipelineKey& key)
{
    for (auto& entry: pipelines)
    {
        if (entry.key == key)
            return *entry.shader;
    }

    auto shader = makeOwned<BasicLitShader>();
    auto desc = GPU::RenderPipelineDescriptor {};
    desc.colorFormat = key.colorFormat;
    desc.sampleCount = key.sampleCount;
    desc.topology = key.topology;
    desc.cullMode = key.cullMode;
    desc.frontFace = key.frontFace;
    desc.blendMode = key.blendMode;
    desc.depth = true;
    desc.depthCompare = GPU::DepthCompare::LessEqual;
    desc.depthWrite = key.depthWrite;
    shader->prepare(desc);

    auto* pointer = shader.get();
    pipelines.add(PipelineEntry {key, std::move(shader)});
    return *pointer;
}

void Renderer::draw(GPU::RenderPass& pass,
                    const GpuModel& model,
                    const OrbitCamera& camera,
                    GPU::PixelFormat colorFormat,
                    int sampleCount,
                    const RenderOptions& options)
{
    if (!model.isValid() || model.instances.empty())
        return;

    auto aspect = pass.targetHeight() > 0
                      ? static_cast<float>(pass.targetWidth())
                            / static_cast<float>(pass.targetHeight())
                      : 1.f;
    auto viewMatrix = camera.viewMatrix();
    auto viewProjection = camera.projectionMatrix(aspect) * viewMatrix;
    auto lightDir = resolvedLightDirection(options.lightDirection);

    const auto defaultMaterial = GpuMaterial {};
    auto opaqueDraws = Vector<DrawItem> {};
    auto blendDraws = Vector<DrawItem> {};

    for (const auto& instance: model.instances)
    {
        if (instance.meshIndex < 0 || instance.meshIndex >= model.meshes.size())
            continue;

        const auto& mesh = model.meshes[instance.meshIndex];

        for (const auto& primitive: mesh.primitives)
        {
            if (!primitive.vertexBuffer.has_value()
                || !primitive.vertexBuffer->isValid() || primitive.vertexCount <= 0)
            {
                continue;
            }

            const auto* material =
                (primitive.materialIndex >= 0
                 && primitive.materialIndex < model.materials.size())
                    ? &model.materials[primitive.materialIndex]
                    : &defaultMaterial;

            auto item = DrawItem {&instance, &primitive, material, 0.f};

            if (material->alphaMode == AlphaMode::Blend)
            {
                auto localCentre = primitive.bounds.empty()
                                       ? mesh.bounds.centre()
                                       : primitive.bounds.centre();
                auto worldCentre = transformPoint(instance.worldMatrix, localCentre);
                auto viewPos = transformPoint(viewMatrix, worldCentre);
                item.viewDepth = viewPos.z;
                blendDraws.add(item);
            }
            else
            {
                opaqueDraws.add(item);
            }
        }
    }

    std::sort(blendDraws.begin(),
              blendDraws.end(),
              [](const DrawItem& a, const DrawItem& b)
              { return a.viewDepth < b.viewDepth; });

    auto drawList = [&](const Vector<DrawItem>& items)
    {
        for (const auto& item: items)
        {
            const auto& instance = *item.instance;
            const auto& primitive = *item.primitive;
            const auto& material = *item.material;

            auto isBlend = material.alphaMode == AlphaMode::Blend;
            auto isMask = material.alphaMode == AlphaMode::Mask;

            auto key = PipelineKey {};
            key.colorFormat = colorFormat;
            key.sampleCount = sampleCount;
            key.topology = primitive.topology;
            key.cullMode =
                material.doubleSided ? GPU::CullMode::None : GPU::CullMode::Back;
            key.frontFace = instance.mirrored ? GPU::Winding::Clockwise
                                              : GPU::Winding::CounterClockwise;
            key.blendMode =
                isBlend ? GPU::BlendMode::AlphaBlend : GPU::BlendMode::None;
            key.depthWrite = !isBlend;

            auto& shader = shaderFor(key);
            shader.modelMatrix = instance.worldMatrix;
            shader.normalMatrix = instance.normalMatrix;
            shader.viewProjection = viewProjection;
            shader.baseColourFactor = material.baseColourFactor;
            shader.emissiveFactor = material.emissiveFactor;
            shader.lightDirection = lightDir;
            shader.alphaCutoff = isMask ? material.alphaCutoff : 0.f;
            shader.useUv1 = material.baseColourTexCoord == 1 ? 1.f : 0.f;
            shader.isUnlit = (options.unlit || material.unlit) ? 1.f : 0.f;

            auto hasValidTexture =
                material.baseColourTexture >= 0
                && material.baseColourTexture < model.textures.size()
                && model.textures[material.baseColourTexture].isValid();

            if (hasValidTexture)
            {
                shader.baseColourTexture =
                    model.textures[material.baseColourTexture];
                shader.useBaseColourTexture = 1.f;
            }
            else
            {
                shader.baseColourTexture = *model.fallbackWhiteTexture;
                shader.useBaseColourTexture = 0.f;
            }

            auto hasValidSampler =
                material.baseColourSampler >= 0
                && material.baseColourSampler < model.samplers.size()
                && model.samplers[material.baseColourSampler].isValid();

            shader.baseColourSampler =
                hasValidSampler ? model.samplers[material.baseColourSampler]
                                : model.defaultSampler;

            pass.bind(shader, *primitive.vertexBuffer);

            if (primitive.indexCount > 0 && primitive.indexBuffer.has_value()
                && primitive.indexBuffer->isValid())
            {
                pass.drawIndexed(*primitive.indexBuffer,
                                 primitive.indexCount,
                                 primitive.indexFormat);
            }
            else
            {
                pass.draw(primitive.vertexCount);
            }
        }
    };

    drawList(opaqueDraws);
    drawList(blendDraws);
}
} // namespace BlenderSupport::Render
