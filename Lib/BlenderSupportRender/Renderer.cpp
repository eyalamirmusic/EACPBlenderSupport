#include "Renderer.h"

#include "Shaders/PbrShader.h"
#include "Shaders/ResolveExpandShader.h"
#include "Shaders/TonemapShader.h"

#include <BlenderSupport/Lighting/LumaWeightedResolve.h>
#include <BlenderSupport/Maths/NormalMatrix.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace BlenderSupport::Render
{
namespace
{
struct InstancePose
{
    Mat4 worldMatrix;
    Mat4 normalMatrix;
    bool mirrored = false;
};

struct DrawItem
{
    const DrawInstance* instance = nullptr;
    const GpuPrimitive* primitive = nullptr;
    const GpuMaterial* material = nullptr;
    InstancePose pose;
    bool skinned = false;
    float viewDistance = 0.f;

    // The instances one instanced draw puts at pose; null for a single draw.
    const InstanceBatch* batch = nullptr;
};

struct StreamedPalette
{
    GPU::BufferRange range;
    bool mirrored = false;
    bool written = false;
};

static_assert(sizeof(Mat4) == sizeof(float) * 16);

InstancePose restPoseOf(const DrawInstance& instance)
{
    return {instance.worldMatrix, instance.normalMatrix, instance.mirrored};
}

InstancePose poseAt(const Mat4& world)
{
    return {world, normalMatrixFor(world), isMirroring(world)};
}

InstancePose poseOf(const DrawInstance& instance,
                    const ModelDeformation& deformation)
{
    const auto* animated = deformation.nodeWorldMatrix(instance.nodeIndex);
    return animated == nullptr ? restPoseOf(instance) : poseAt(*animated);
}

bool isSkinnedDraw(const DrawInstance& instance, const GpuPrimitive& primitive)
{
    return primitive.skinned && instance.isSkinned();
}

Vector<Mat4> mergedPalette(const Vector<Mat4>& rest, Span<const Mat4> supplied)
{
    auto palette = rest;

    for (int i = 0; i < std::min(palette.size(), supplied.size()); ++i)
        palette[i] = supplied[i];

    if (palette.empty())
        palette.add(Mat4 {});

    return palette;
}

Span<const float> morphWeightsFor(const DrawInstance& instance,
                                  const ModelDeformation& deformation)
{
    auto animated = deformation.morphWeightsOf(instance.nodeIndex);
    return animated.empty() ? Span<const float> {instance.morphWeights} : animated;
}

// transmissive holds the opaque and masked draws with transmission when they
// are kept apart to see a copy of the rest; otherwise they are in opaque.
struct DrawLists
{
    Vector<DrawItem> opaque;
    Vector<DrawItem> transmissive;
    Vector<DrawItem> blended;
};

bool isTransmissive(const GpuMaterial& material, bool forceUnlit)
{
    return !forceUnlit && !material.unlit && material.extensions.hasTransmission();
}

bool drawsBehindTransmission(const GpuMaterial& material, bool forceUnlit)
{
    return material.alphaMode != AlphaMode::Blend
           && isTransmissive(material, forceUnlit);
}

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

// Where the palette's joints, on average, carry a point bound to the mesh:
// the point itself in the rest pose, and a skinned primitive's rough
// whereabouts once the skeleton moves, which is enough to sort it.
Vec3 skinnedCentre(const Vec3& localCentre, Span<const Mat4> palette)
{
    if (palette.empty())
        return localCentre;

    auto sum = Vec3 {};

    for (const auto& joint: palette)
        sum = sum + transformPoint(joint, localCentre);

    return sum * (1.f / static_cast<float>(palette.size()));
}

float viewDistanceOf(const Mat4& worldMatrix,
                     const GpuMesh& mesh,
                     const GpuPrimitive& primitive,
                     Span<const Mat4> skinPalette,
                     const Mat4& viewMatrix)
{
    auto localCentre =
        primitive.bounds.empty() ? mesh.bounds.centre() : primitive.bounds.centre();
    auto meshCentre = skinnedCentre(localCentre, skinPalette);
    auto worldCentre = transformPoint(worldMatrix, meshCentre);
    return -transformPoint(viewMatrix, worldCentre).z;
}

// Blended primitives are sorted back to front one instance at a time, which
// one instanced draw cannot do, so an instanced node's blended primitives are
// drawn once per instance, each at its own world matrix.
template <typename AddDraw>
void addPerInstanceDraws(const DrawInstance& instance,
                         const InstancePose& nodePose,
                         AddDraw&& add)
{
    for (const auto& batch: instance.instanceBatches)
        for (const auto& local: batch.matrices)
            add(poseAt(nodePose.worldMatrix * local), nullptr);
}

template <typename Visit>
void forEachDrawable(const GpuModel& model,
                     const GpuMaterial& fallbackMaterial,
                     Visit&& visit)
{
    for (const auto& instance: model.instances)
    {
        if (instance.meshIndex < 0 || instance.meshIndex >= model.meshes.size())
            continue;

        for (const auto& primitive: model.meshes[instance.meshIndex].primitives)
            if (isDrawable(primitive))
                visit(materialFor(model, primitive, fallbackMaterial));
    }
}

bool hasTransmissiveDraws(const GpuModel& model, bool forceUnlit)
{
    if (forceUnlit || !model.isValid())
        return false;

    const auto fallbackMaterial = GpuMaterial {};
    auto found = false;
    forEachDrawable(model,
                    fallbackMaterial,
                    [&](const GpuMaterial& material)
                    { found = found || isTransmissive(material, forceUnlit); });
    return found;
}

DrawLists collectDrawLists(const GpuModel& model,
                           const Mat4& viewMatrix,
                           const GpuMaterial& fallbackMaterial,
                           const ModelDeformation& deformation,
                           bool separateTransmissive,
                           bool forceUnlit)
{
    auto lists = DrawLists {};

    if (!model.isValid())
        return lists;

    for (const auto& instance: model.instances)
    {
        if (instance.meshIndex < 0 || instance.meshIndex >= model.meshes.size())
            continue;

        const auto& mesh = model.meshes[instance.meshIndex];
        auto instancePose = poseOf(instance, deformation);

        for (const auto& primitive: mesh.primitives)
        {
            if (!isDrawable(primitive))
                continue;

            const auto& material = materialFor(model, primitive, fallbackMaterial);
            auto skinned = isSkinnedDraw(instance, primitive);
            auto palette = skinned ? deformation.skinPalette(instance.nodeIndex)
                                   : Span<const Mat4> {};
            auto blended = material.alphaMode == AlphaMode::Blend;
            auto& list = blended ? lists.blended
                         : separateTransmissive
                                 && drawsBehindTransmission(material, forceUnlit)
                             ? lists.transmissive
                             : lists.opaque;

            auto add = [&](const InstancePose& pose, const InstanceBatch* batch)
            {
                auto distance = viewDistanceOf(
                    pose.worldMatrix, mesh, primitive, palette, viewMatrix);
                list.add(DrawItem {&instance,
                                   &primitive,
                                   &material,
                                   pose,
                                   skinned,
                                   distance,
                                   batch});
            };

            if (!instance.isInstanced())
                add(instancePose, nullptr);
            else if (blended)
                addPerInstanceDraws(instance, instancePose, add);
            else
                for (const auto& batch: instance.instanceBatches)
                    add(instancePose, &batch);
        }
    }

    auto frontToBack = [](const DrawItem& a, const DrawItem& b)
    { return a.viewDistance < b.viewDistance; };
    std::stable_sort(lists.opaque.begin(), lists.opaque.end(), frontToBack);
    std::stable_sort(
        lists.transmissive.begin(), lists.transmissive.end(), frontToBack);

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

GPU::Texture makeExpandedTarget(int width, int height)
{
    auto desc = GPU::TextureDescriptor {};
    desc.width = width;
    desc.height = height;
    desc.format = Renderer::hdrFormat;
    desc.renderTarget = true;
    return GPU::Device::shared().makeTexture(desc, nullptr);
}

PbrShadingRate shadingRateFor(const RenderOptions& options, int sampleCount)
{
    auto perSample = options.sampleShading && sampleCount > 1
                     && GPU::Device::shared().supportsSampleRateShading();
    return perSample ? PbrShadingRate::PerSample : PbrShadingRate::PerPixel;
}

float resolveWeightFor(const RenderOptions& options, int sampleCount)
{
    if (!options.lumaWeightedResolve || sampleCount <= 1 || options.bloom.enabled)
        return 0.f;

    return std::max(options.exposure, 0.f);
}

Graphics::Color storedClearColour(const Graphics::Color& clear, float weight)
{
    auto stored = compressForResolve({clear.r, clear.g, clear.b}, weight);
    return {stored.x, stored.y, stored.z, clear.a};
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

const ShadowFrame& Renderer::shadowFrame() const
{
    return shadowMaps.lastFrame();
}

const SceneDraws& Renderer::lastSceneDraws() const
{
    return sceneDraws;
}

PbrShader& Renderer::shaderFor(const PipelineKey& key)
{
    for (auto& entry: pipelines)
    {
        if (entry.key == key)
            return *entry.shader;
    }

    auto shader = makeOwned<PbrShader>(key.shadingRate);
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
    auto& entry = tonemapShaders[key.withBloom ? 1 : 0];

    if (entry.shader && entry.key == key)
        return *entry.shader;

    entry.shader = makeOwned<TonemapShader>(
        key.withBloom ? TonemapInput::SceneWithBloom : TonemapInput::Scene);
    entry.key = key;

    auto desc = GPU::RenderPipelineDescriptor {};
    desc.colorFormat = key.colorFormat;
    desc.sampleCount = key.sampleCount;
    desc.depth = false;
    entry.shader->prepare(desc, makeTonemapOverrides(key.tonemapper));

    return *entry.shader;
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

const GPU::Texture& Renderer::expandedScene(GPU::Frame& frame,
                                            const GPU::Texture& target)
{
    if (resolveWeight <= 0.f)
        return target;

    if (!expandedTexture.has_value() || expandedTexture->width() != target.width()
        || expandedTexture->height() != target.height())
        expandedTexture = makeExpandedTarget(target.width(), target.height());

    if (!expandedTexture->isValid())
        return target;

    if (!expandShader)
    {
        expandShader = makeOwned<ResolveExpandShader>();
        auto desc = GPU::RenderPipelineDescriptor {};
        desc.colorFormat = GPU::pixelFormatFor(hdrFormat);
        desc.depth = false;
        expandShader->prepare(desc);
    }

    expandShader->resolvedImage = target;
    expandShader->resolveWeight = resolveWeight;

    auto pass = frame.beginPass(*expandedTexture, GPU::RenderPassDescriptor {});
    pass.draw(*expandShader);
    return *expandedTexture;
}

PbrEnvironment Renderer::pbrEnvironment(const RenderOptions& options) const
{
    auto result = environmentLighting.has_value()
                      ? PbrEnvironment::from(*environmentLighting)
                      : PbrEnvironment::neutral();
    result.intensity = options.environmentIntensity;
    return result;
}

GPU::BufferRange Renderer::streamPalette(Span<const Mat4> palette)
{
    if (!jointPalettes)
        jointPalettes = makeOwned<GPU::StreamingBuffers>(GPU::BufferUsage::Storage);

    auto bytes = static_cast<std::int64_t>(palette.size()) * sizeof(Mat4);
    return jointPalettes->write(palette.data(), bytes);
}

Vector<ShadowCaster> Renderer::shadowCasters(const GpuModel& model,
                                             const ModelDeformation& deformation)
{
    static const auto fallbackMaterial = GpuMaterial {};
    auto casters = Vector<ShadowCaster> {};

    if (!model.isValid())
        return casters;

    for (const auto& instance: model.instances)
    {
        if (instance.meshIndex < 0 || instance.meshIndex >= model.meshes.size())
            continue;

        const auto& mesh = model.meshes[instance.meshIndex];
        auto pose = poseOf(instance, deformation);
        auto palette = std::optional<GPU::BufferRange> {};

        for (const auto& primitive: mesh.primitives)
        {
            if (!isDrawable(primitive))
                continue;

            if (isSkinnedDraw(instance, primitive) && !palette.has_value())
            {
                auto joints =
                    mergedPalette(instance.restPalette,
                                  deformation.skinPalette(instance.nodeIndex));
                palette = streamPalette(joints);
            }

            auto caster = ShadowCaster {};
            caster.primitive = &primitive;
            caster.material = &materialFor(model, primitive, fallbackMaterial);
            caster.worldMatrix = pose.worldMatrix;
            caster.jointPalette =
                isSkinnedDraw(instance, primitive) ? palette : std::nullopt;
            caster.morphWeights = morphWeightsFor(instance, deformation);

            if (!instance.isInstanced())
                casters.add(caster);

            for (const auto& batch: instance.instanceBatches)
            {
                caster.instances = &batch;
                casters.add(caster);
            }
        }
    }

    return casters;
}

void Renderer::render(GPU::Frame& frame,
                      const GpuModel& model,
                      const OrbitCamera& camera,
                      const RenderOptions& options,
                      const ModelDeformation& deformation)
{
    render(frame, model, camera.sceneCamera(), options, deformation);
}

void Renderer::drawScene(GPU::RenderPass& pass,
                         const GpuModel& model,
                         const OrbitCamera& camera,
                         GPU::PixelFormat colorFormat,
                         int sampleCount,
                         const RenderOptions& options,
                         const ModelDeformation& deformation)
{
    drawScene(pass,
              model,
              camera.sceneCamera(),
              colorFormat,
              sampleCount,
              options,
              deformation);
}

void Renderer::render(GPU::Frame& frame,
                      const GpuModel& model,
                      const SceneCamera& camera,
                      const RenderOptions& options,
                      const ModelDeformation& deformation)
{
    auto size = frame.pixelSize();
    auto width = pixelExtent(size.x);
    auto height = pixelExtent(size.y);

    if (width <= 0 || height <= 0)
        return;

    environment().bake(frame);

    auto sampleCount = supportedSampleCount(options.sampleCount);
    auto weight = resolveWeightFor(options, sampleCount);
    auto clear = storedClearColour(options.clearColor, weight);
    const auto& target = hdrTargetFor(
        {width, height, sampleCount, Vec4 {clear.r, clear.g, clear.b, clear.a}});

    if (!target.isValid())
        return;

    resolveWeight = weight;

    auto casters = options.shadows.enabled ? shadowCasters(model, deformation)
                                           : Vector<ShadowCaster> {};
    shadowMaps.render(frame,
                      model,
                      Span<const ShadowCaster>(casters.data(), casters.size()),
                      camera,
                      static_cast<float>(width) / static_cast<float>(height),
                      options.shadows);

    auto drawPart = [&](const GPU::RenderPassDescriptor& descriptor,
                        ScenePart part,
                        const SceneColourPyramid* scene)
    {
        auto pass = frame.beginPass(target, descriptor);
        drawScenePart(pass,
                      model,
                      camera,
                      GPU::pixelFormatFor(hdrFormat),
                      target.sampleCount(),
                      options,
                      deformation,
                      part,
                      scene);
    };

    auto scenePass = GPU::RenderPassDescriptor {};
    scenePass.clearColor = clear;

    if (!hasTransmissiveDraws(model, options.unlit))
    {
        drawPart(scenePass, ScenePart::everything, nullptr);
    }
    else
    {
        scenePass.depthAction = GPU::DepthAction::Keep;
        drawPart(scenePass, ScenePart::beforeCopy, nullptr);

        auto copied = sceneColourPyramid.build(frame, target);

        auto behindPass = GPU::RenderPassDescriptor {};
        behindPass.clear = false;
        behindPass.depthAction = GPU::DepthAction::Resume;
        drawPart(behindPass,
                 ScenePart::afterCopy,
                 copied ? &sceneColourPyramid : nullptr);
    }

    const auto& scene = expandedScene(frame, target);
    resolveWeight = 0.f;

    auto withBloom = bloomChain.render(frame, scene, options.bloom);

    auto& tonemap = tonemapShaderFor({GPU::pixelFormatFor(frame.drawableFormat()),
                                      std::max(options.targetSampleCount, 1),
                                      options.tonemapper,
                                      withBloom});
    tonemap.hdrImage = scene;
    tonemap.exposure = options.exposure;

    if (withBloom)
        bloomChain.setComposite(tonemap.bloom, options.bloom.intensity);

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
    skyOptions.resolveWeight = resolveWeight;
    sky.draw(pass, *environmentLighting, view, projection, skyOptions);
}

void Renderer::drawScene(GPU::RenderPass& pass,
                         const GpuModel& model,
                         const SceneCamera& camera,
                         GPU::PixelFormat colorFormat,
                         int sampleCount,
                         const RenderOptions& options,
                         const ModelDeformation& deformation)
{
    drawScenePart(pass,
                  model,
                  camera,
                  colorFormat,
                  sampleCount,
                  options,
                  deformation,
                  ScenePart::everything,
                  nullptr);
}

void Renderer::drawScenePart(GPU::RenderPass& pass,
                             const GpuModel& model,
                             const SceneCamera& camera,
                             GPU::PixelFormat colorFormat,
                             int sampleCount,
                             const RenderOptions& options,
                             const ModelDeformation& deformation,
                             ScenePart part,
                             const SceneColourPyramid* scene)
{
    auto aspect = pass.targetHeight() > 0
                      ? static_cast<float>(pass.targetWidth())
                            / static_cast<float>(pass.targetHeight())
                      : 1.f;
    auto viewMatrix = camera.view;
    auto projection = camera.projection(aspect);
    auto viewProjection = projection * viewMatrix;
    auto cameraPosition = camera.eye;
    auto drawsShadows = options.shadows.enabled && shadowMaps.hasMaps();
    auto environmentForDraws = pbrEnvironment(options);

    const auto fallbackMaterial = GpuMaterial {};
    auto lists = collectDrawLists(model,
                                  viewMatrix,
                                  fallbackMaterial,
                                  deformation,
                                  part != ScenePart::everything,
                                  options.unlit);

    if (part != ScenePart::afterCopy)
        sceneDraws = {};

    if (part == ScenePart::afterCopy)
        sceneDraws.sceneColourCopied =
            scene != nullptr && scene->buffer() != nullptr;

    auto palettes = Vector<StreamedPalette> {};
    palettes.resize(model.instances.size(), StreamedPalette {});

    auto paletteFor = [&](const DrawInstance& instance) -> const StreamedPalette&
    {
        auto& entry = palettes[static_cast<int>(&instance - model.instances.data())];

        if (!entry.written)
        {
            auto palette = mergedPalette(
                instance.restPalette, deformation.skinPalette(instance.nodeIndex));
            entry.range = streamPalette(palette);
            entry.mirrored = palette[0].linearDeterminant() < 0.f;
            entry.written = true;
        }

        return entry;
    };

    auto drawList = [&](const Vector<DrawItem>& items)
    {
        for (const auto& item: items)
        {
            const auto& instance = *item.instance;
            const auto& primitive = *item.primitive;
            const auto& material = *item.material;
            const auto* palette = item.skinned ? &paletteFor(instance) : nullptr;
            auto paletteMirrored = palette != nullptr && palette->mirrored;
            auto batchMirrored = item.batch != nullptr && item.batch->mirrored;
            auto mirrored = (item.pose.mirrored != paletteMirrored) != batchMirrored;

            auto isBlend = material.alphaMode == AlphaMode::Blend;

            auto key = PipelineKey {};
            key.colorFormat = colorFormat;
            key.sampleCount = sampleCount;
            key.topology = primitive.topology;
            key.cullMode =
                material.doubleSided ? GPU::CullMode::None : GPU::CullMode::Back;
            key.frontFace =
                mirrored ? GPU::Winding::Clockwise : GPU::Winding::CounterClockwise;
            key.blendMode =
                isBlend ? GPU::BlendMode::AlphaBlend : GPU::BlendMode::None;
            key.depthWrite = !isBlend;
            key.shadingRate = shadingRateFor(options, sampleCount);
            key.features = pbrFeaturesFor(
                model, material, environmentForDraws, colorFormat, options.unlit);
            key.features.skinning = item.skinned;
            key.features.morphTargets = primitive.hasMorphTargets();
            key.features.shadows = drawsShadows && !key.features.unlit;
            key.features.instances = item.batch != nullptr;

            auto& shader = shaderFor(key);
            shader.modelMatrix = item.pose.worldMatrix;
            shader.normalMatrix = item.pose.normalMatrix;
            shader.viewProjection = viewProjection;
            shader.cameraPosition = cameraPosition;
            bindMaterial(shader,
                         model,
                         material,
                         primitive.morphTargetCount,
                         options.specularAntialiasing,
                         resolveWeight);
            bindMorphTargets(
                shader, model, primitive, morphWeightsFor(instance, deformation));

            if (palette != nullptr)
                bindJointMatrices(shader, palette->range);
            else
                bindNoJointMatrices(shader, model);

            bindLights(shader, model);
            bindEnvironment(shader, model, environmentForDraws);
            bindSceneColour(shader, model, scene);
            shadowMaps.bind(shader, model);
            setInstanceTransforms(shader, model, item.batch);

            pass.bind(shader, *primitive.vertexBuffer);
            drawPrimitive(pass, shader, primitive, item.batch);
            ++sceneDraws.draws;
            sceneDraws.instances += item.batch != nullptr ? item.batch->count() : 1;

            if (drawsBehindTransmission(material, options.unlit))
                ++sceneDraws.transmissiveDraws;
        }
    };

    if (part != ScenePart::afterCopy)
    {
        drawList(lists.opaque);
        drawSky(pass, viewMatrix, projection, colorFormat, sampleCount, options);
    }

    if (part != ScenePart::beforeCopy)
    {
        drawList(lists.transmissive);
        drawList(lists.blended);
    }
}

const SceneColourPyramid& Renderer::sceneColour() const
{
    return sceneColourPyramid;
}

const Blocks::Bloom& Renderer::bloom() const
{
    return bloomChain;
}
} // namespace BlenderSupport::Render
