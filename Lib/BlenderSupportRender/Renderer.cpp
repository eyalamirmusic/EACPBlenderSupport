#include "Renderer.h"

#include "Shaders/PbrShader.h"
#include "Shaders/TonemapShader.h"

#include <algorithm>
#include <cmath>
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
    float viewDistance = 0.f;
};

struct DrawLists
{
    Vector<DrawItem> opaque;
    Vector<DrawItem> blended;
};

bool isDrawable(const GpuPrimitive& primitive)
{
    return primitive.vertexBuffer.has_value() && primitive.vertexBuffer->isValid()
           && primitive.vertexCount > 0;
}

const GpuMaterial& materialFor(const GpuModel& model,
                               const GpuPrimitive& primitive,
                               const GpuMaterial& fallback)
{
    if (primitive.materialIndex >= 0
        && primitive.materialIndex < model.materials.size())
        return model.materials[primitive.materialIndex];

    return fallback;
}

float viewDistanceOf(const DrawInstance& instance,
                     const GpuMesh& mesh,
                     const GpuPrimitive& primitive,
                     const Mat4& viewMatrix)
{
    auto localCentre =
        primitive.bounds.empty() ? mesh.bounds.centre() : primitive.bounds.centre();
    auto worldCentre = transformPoint(instance.worldMatrix, localCentre);
    return -transformPoint(viewMatrix, worldCentre).z;
}

DrawLists collectDrawLists(const GpuModel& model,
                           const Mat4& viewMatrix,
                           const GpuMaterial& fallbackMaterial)
{
    auto lists = DrawLists {};

    if (!model.isValid())
        return lists;

    for (const auto& instance: model.instances)
    {
        if (instance.meshIndex < 0 || instance.meshIndex >= model.meshes.size())
            continue;

        const auto& mesh = model.meshes[instance.meshIndex];

        for (const auto& primitive: mesh.primitives)
        {
            if (!isDrawable(primitive))
                continue;

            const auto& material = materialFor(model, primitive, fallbackMaterial);
            auto distance = viewDistanceOf(instance, mesh, primitive, viewMatrix);
            auto item = DrawItem {&instance, &primitive, &material, distance};

            if (material.alphaMode == AlphaMode::Blend)
                lists.blended.add(item);
            else
                lists.opaque.add(item);
        }
    }

    std::stable_sort(lists.opaque.begin(),
                     lists.opaque.end(),
                     [](const DrawItem& a, const DrawItem& b)
                     { return a.viewDistance < b.viewDistance; });

    std::stable_sort(lists.blended.begin(),
                     lists.blended.end(),
                     [](const DrawItem& a, const DrawItem& b)
                     { return a.viewDistance > b.viewDistance; });

    return lists;
}

int pixelExtent(float size)
{
    return std::max(0, static_cast<int>(std::lround(size)));
}

int supportedSampleCount(int requested)
{
    if (requested <= 1)
        return 1;

    if (GPU::Device::shared().supportsSampleCount(requested))
        return requested;

    return 1;
}

GPU::Texture
    makeHdrTarget(int width, int height, int sampleCount, const Vec4& clearColor)
{
    auto desc = GPU::TextureDescriptor {};
    desc.width = width;
    desc.height = height;
    desc.format = Renderer::hdrFormat;
    desc.renderTarget = true;
    desc.depth = true;
    desc.sampleCount = sampleCount;
    desc.clearColor = {clearColor.x, clearColor.y, clearColor.z, clearColor.w};
    return GPU::Device::shared().makeTexture(desc, nullptr);
}
} // namespace

Graphics::Color displayedBackground(const RenderOptions& options)
{
    return toDisplay(options.clearColor, options.exposure, options.tonemapper);
}

Renderer::Renderer() = default;
Renderer::~Renderer() = default;
Renderer::Renderer(Renderer&&) noexcept = default;
Renderer& Renderer::operator=(Renderer&&) noexcept = default;

void Renderer::setEnvironment(EnvironmentLighting environmentToUse)
{
    environmentLighting.emplace(std::move(environmentToUse));
}

EnvironmentLighting& Renderer::environment()
{
    if (!environmentLighting.has_value())
        environmentLighting.emplace(EnvironmentLighting::neutral());

    return *environmentLighting;
}

bool Renderer::hasEnvironment() const
{
    return environmentLighting.has_value();
}

const GPU::Texture* Renderer::hdrTarget() const
{
    return hdrTexture.has_value() ? &*hdrTexture : nullptr;
}

int Renderer::hdrSampleCount() const
{
    return hdrTexture.has_value() ? hdrTexture->sampleCount() : 0;
}

PbrShader& Renderer::shaderFor(const PipelineKey& key)
{
    for (auto& entry: pipelines)
    {
        if (entry.key == key)
            return *entry.shader;
    }

    auto shader = makeOwned<PbrShader>();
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
    shader->prepare(desc, key.features.overrides());

    auto* pointer = shader.get();
    pipelines.add(PipelineEntry {key, std::move(shader)});
    return *pointer;
}

TonemapShader& Renderer::tonemapShaderFor(const TonemapKey& key)
{
    if (tonemapShader && tonemapKey == key)
        return *tonemapShader;

    tonemapShader = makeOwned<TonemapShader>();
    tonemapKey = key;

    auto desc = GPU::RenderPipelineDescriptor {};
    desc.colorFormat = key.colorFormat;
    desc.sampleCount = 1;
    desc.depth = false;
    tonemapShader->prepare(desc);

    return *tonemapShader;
}

const GPU::Texture& Renderer::hdrTargetFor(const HdrTargetKey& key)
{
    if (hdrTexture.has_value() && hdrKey == key)
        return *hdrTexture;

    hdrKey = key;
    hdrTexture =
        makeHdrTarget(key.width, key.height, key.sampleCount, key.clearColor);

    if (!hdrTexture->isValid() && key.sampleCount > 1)
        hdrTexture = makeHdrTarget(key.width, key.height, 1, key.clearColor);

    return *hdrTexture;
}

PbrEnvironment Renderer::pbrEnvironment(const RenderOptions& options) const
{
    auto result = environmentLighting.has_value()
                      ? PbrEnvironment::from(*environmentLighting)
                      : PbrEnvironment::neutral();
    result.intensity = options.environmentIntensity;
    return result;
}

void Renderer::render(GPU::Frame& frame,
                      const GpuModel& model,
                      const OrbitCamera& camera,
                      const RenderOptions& options)
{
    auto size = frame.pixelSize();
    auto width = pixelExtent(size.x);
    auto height = pixelExtent(size.y);

    if (width <= 0 || height <= 0)
        return;

    environment().bake(frame);

    const auto& clear = options.clearColor;
    const auto& target = hdrTargetFor({width,
                                       height,
                                       supportedSampleCount(options.sampleCount),
                                       Vec4 {clear.r, clear.g, clear.b, clear.a}});

    if (!target.isValid())
        return;

    {
        auto scenePass = GPU::RenderPassDescriptor {};
        scenePass.clearColor = options.clearColor;
        auto pass = frame.beginPass(target, scenePass);
        drawScene(pass,
                  model,
                  camera,
                  GPU::pixelFormatFor(hdrFormat),
                  target.sampleCount(),
                  options);
    }

    auto& tonemap = tonemapShaderFor({GPU::pixelFormatFor(frame.drawableFormat())});
    tonemap.hdrImage = target;
    tonemap.exposure = options.exposure;
    tonemap.operatorIndex = static_cast<float>(options.tonemapper);

    auto pass = frame.beginPass();
    pass.draw(tonemap);
}

void Renderer::drawSky(GPU::RenderPass& pass,
                       const Mat4& view,
                       const Mat4& projection,
                       GPU::PixelFormat colorFormat,
                       int sampleCount,
                       const RenderOptions& options)
{
    if (!options.showSky || !environmentLighting.has_value())
        return;

    auto skyOptions = SkyOptions {};
    skyOptions.colorFormat = colorFormat;
    skyOptions.sampleCount = sampleCount;
    skyOptions.depth = true;
    skyOptions.intensity = options.environmentIntensity;
    skyOptions.blur = options.skyBlur;
    sky.draw(pass, *environmentLighting, view, projection, skyOptions);
}

void Renderer::drawScene(GPU::RenderPass& pass,
                         const GpuModel& model,
                         const OrbitCamera& camera,
                         GPU::PixelFormat colorFormat,
                         int sampleCount,
                         const RenderOptions& options)
{
    auto aspect = pass.targetHeight() > 0
                      ? static_cast<float>(pass.targetWidth())
                            / static_cast<float>(pass.targetHeight())
                      : 1.f;
    auto viewMatrix = camera.viewMatrix();
    auto projection = camera.projectionMatrix(aspect);
    auto viewProjection = projection * viewMatrix;
    auto cameraPosition = camera.eyePosition();
    auto environmentForDraws = pbrEnvironment(options);

    const auto fallbackMaterial = GpuMaterial {};
    auto lists = collectDrawLists(model, viewMatrix, fallbackMaterial);

    auto drawList = [&](const Vector<DrawItem>& items)
    {
        for (const auto& item: items)
        {
            const auto& instance = *item.instance;
            const auto& primitive = *item.primitive;
            const auto& material = *item.material;

            auto isBlend = material.alphaMode == AlphaMode::Blend;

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
            key.features = pbrFeaturesFor(
                model, material, environmentForDraws, colorFormat, options.unlit);

            auto& shader = shaderFor(key);
            shader.modelMatrix = instance.worldMatrix;
            shader.normalMatrix = instance.normalMatrix;
            shader.viewProjection = viewProjection;
            shader.cameraPosition = cameraPosition;
            bindMaterial(shader, model, material);
            bindLights(shader, model);
            bindEnvironment(shader, model, environmentForDraws);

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

    drawList(lists.opaque);
    drawSky(pass, viewMatrix, projection, colorFormat, sampleCount, options);
    drawList(lists.blended);
}
} // namespace BlenderSupport::Render
