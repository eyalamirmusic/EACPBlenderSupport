#include "ShadowRenderer.h"

#include "../Deformation.h"
#include "../Shaders/PbrShader.h"
#include "../Shaders/ShadowCasterShader.h"
#include "ShadowLayout.h"

#include <BlenderSupport/Lighting/Directions.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>

namespace BlenderSupport::Render
{
namespace
{
constexpr auto recordWidth = 4;

bool hasTexture(const GpuModel& model, const GpuTextureSlot& slot)
{
    return slot.texture >= 0 && slot.texture < model.textures.size()
           && model.textures[slot.texture].isValid();
}

const GPU::Sampler& samplerFor(const GpuModel& model, const GpuTextureSlot& slot)
{
    auto valid = slot.sampler >= 0 && slot.sampler < model.samplers.size()
                 && model.samplers[slot.sampler].isValid();
    return valid ? model.samplers[slot.sampler] : model.defaultSampler;
}

bool castsShadow(const ShadowCaster& caster)
{
    const auto& primitive = *caster.primitive;
    auto triangles = primitive.topology == GPU::PrimitiveTopology::Triangles
                     || primitive.topology == GPU::PrimitiveTopology::TriangleStrip;
    return triangles && caster.material->alphaMode != AlphaMode::Blend
           && primitive.vertexBuffer.has_value() && primitive.vertexBuffer->isValid()
           && primitive.vertexCount > 0;
}

// The scene's bounds with room for what animation moves past them.
Bounds paddedBounds(const Bounds& bounds)
{
    if (bounds.empty())
        return bounds;

    auto pad = length(bounds.size()) * 0.05f + 0.01f;
    auto result = bounds;
    result.include(bounds.minimum - Vec3 {pad, pad, pad});
    result.include(bounds.maximum + Vec3 {pad, pad, pad});
    return result;
}

GPU::Texture makeShadowTarget(int size,
                              GPU::TextureType kind,
                              int layers,
                              GPU::TextureFormat colourFormat)
{
    auto desc = GPU::TextureDescriptor {};
    desc.width = size;
    desc.height = size;
    desc.format = colourFormat;
    desc.renderTarget = true;
    desc.depth = true;
    desc.sampleableDepth = true;
    desc.kind = kind;
    desc.arrayLength = kind == GPU::TextureType::TwoDArray ? std::max(layers, 1) : 1;
    return GPU::Device::shared().makeTexture(desc, nullptr);
}

int sliceCount(const GPU::Texture& texture)
{
    return texture.kind() == GPU::TextureType::Cube ? cubeFaceCount
                                                    : texture.arrayLength();
}

void clearDepth(GPU::Frame& frame, const GPU::Texture& target, int slice)
{
    auto colour = GPU::ColorTarget {&target};
    colour.slice = slice;

    auto descriptor = GPU::RenderPassDescriptor {};
    descriptor.depthAction = GPU::DepthAction::Keep;
    descriptor.clearDepth = 1.f;
    descriptor.label = "shadow map";

    auto pass = frame.beginMultiTargetPass(
        std::span<const GPU::ColorTarget> {&colour, 1}, descriptor);
}

void setColumn(Array<float, 16>& matrix, int column, const Vec4& value)
{
    for (int row = 0; row < 4; ++row)
        matrix[column * 4 + row] = value[row];
}

void putRecord(Vector<float>& data, unsigned record, const Vec4& value)
{
    for (int i = 0; i < recordWidth; ++i)
        data[static_cast<int>(record) * recordWidth + i] = value[i];
}

void putMatrix(Vector<float>& data, unsigned firstRecord, const Mat4& matrix)
{
    for (int column = 0; column < 4; ++column)
        putRecord(data,
                  firstRecord + static_cast<unsigned>(column),
                  matrix.column(column));
}

float slotKind(ShadowKind kind)
{
    return static_cast<float>(static_cast<int>(kind));
}

const PunctualLight* lightWithSlot(const Vector<PunctualLight>& lights,
                                   const Vector<ShadowSlot>& slots,
                                   ShadowKind kind,
                                   int layer)
{
    for (int i = 0; i < std::min(lights.size(), slots.size()); ++i)
        if (slots[i].kind == kind && slots[i].layer == layer)
            return &lights[i];

    return nullptr;
}

void dropSlots(Vector<ShadowSlot>& slots, ShadowKind kind)
{
    for (auto& slot: slots)
        if (slot.kind == kind)
            slot = {};
}
} // namespace

ShadowRenderer::ShadowRenderer() = default;
ShadowRenderer::~ShadowRenderer() = default;
ShadowRenderer::ShadowRenderer(ShadowRenderer&&) noexcept = default;
ShadowRenderer& ShadowRenderer::operator=(ShadowRenderer&&) noexcept = default;

const ShadowFrame& ShadowRenderer::lastFrame() const
{
    return frameDrawn;
}

bool ShadowRenderer::hasMaps() const
{
    return frameDrawn.hasMaps() && records.has_value();
}

ShadowCasterShader& ShadowRenderer::casterFor(const CasterKey& key)
{
    for (auto& entry: casterShaders)
        if (entry.key == key)
            return *entry.shader;

    auto shader = makeOwned<ShadowCasterShader>();
    auto desc = GPU::RenderPipelineDescriptor {};
    desc.colorFormat = key.colorFormat;
    desc.sampleCount = 1;
    desc.topology = key.topology;
    desc.cullMode = GPU::CullMode::None;
    desc.depth = true;
    desc.depthCompare = GPU::DepthCompare::LessEqual;
    desc.depthWrite = true;
    desc.depthBias = {.constant = key.biasConstant, .slopeScale = key.biasSlope};

    auto overrides = GPU::OverrideValues {};
    overrides.set("hasBaseColourTexture", key.baseColourTexture);
    overrides.set("hasSkinning", key.skinning);
    overrides.set("hasMorphTargets", key.morphTargets);
    overrides.set("alphaMasked", key.alphaMasked);
    shader->prepare(desc, overrides);

    auto* pointer = shader.get();
    casterShaders.add(CasterEntry {key, std::move(shader)});
    return *pointer;
}

void ShadowRenderer::ensureStandIns(GPU::Frame* frame)
{
    if (!standInArray.has_value())
    {
        standInArray = makeShadowTarget(
            1, GPU::TextureType::TwoDArray, 1, GPU::TextureFormat::R8Unorm);
        standInCube = makeShadowTarget(
            1, GPU::TextureType::Cube, 1, GPU::TextureFormat::R8Unorm);
        standInsCleared = false;
    }

    if (frame == nullptr || standInsCleared)
        return;

    for (const auto* target: {&*standInArray, &*standInCube})
        if (target->isValid())
            for (int slice = 0; slice < sliceCount(*target); ++slice)
                clearDepth(*frame, *target, slice);

    standInsCleared = true;
}

const GPU::Texture& ShadowRenderer::targetFor(std::optional<GPU::Texture>& texture,
                                              TargetKey& current,
                                              const TargetKey& wanted,
                                              GPU::TextureType kind)
{
    if (!texture.has_value() || current != wanted)
    {
        texture = makeShadowTarget(wanted.size, kind, wanted.layers, colourFormat);
        current = wanted;
    }

    return *texture;
}

void ShadowRenderer::drawCasters(GPU::Frame& frame,
                                 const GPU::Texture& target,
                                 int slice,
                                 const Mat4& viewProjection,
                                 const GpuModel& model,
                                 Span<const ShadowCaster> shadowCasters,
                                 const ShadowSettings& settings)
{
    auto colour = GPU::ColorTarget {&target};
    colour.slice = slice;

    auto descriptor = GPU::RenderPassDescriptor {};
    descriptor.depthAction = GPU::DepthAction::Keep;
    descriptor.clearDepth = 1.f;
    descriptor.label = "shadow map";

    auto pass = frame.beginMultiTargetPass(
        std::span<const GPU::ColorTarget> {&colour, 1}, descriptor);
    ++frameDrawn.mapPasses;

    for (const auto& caster: shadowCasters)
    {
        const auto& primitive = *caster.primitive;
        const auto& material = *caster.material;
        auto masked = material.alphaMode == AlphaMode::Mask;
        auto hasMorphs = primitive.hasMorphTargets();

        auto key = CasterKey {};
        key.topology = primitive.topology;
        key.colorFormat = GPU::pixelFormatFor(colourFormat);
        key.baseColourTexture = masked && hasTexture(model, material.baseColour);
        key.alphaMasked = masked;
        key.skinning = caster.jointPalette.has_value();
        key.morphTargets = hasMorphs;
        key.biasConstant = settings.depthBiasConstant;
        key.biasSlope = settings.depthBiasSlope;

        auto& shader = casterFor(key);
        shader.modelMatrix = caster.worldMatrix;
        shader.lightViewProjection = viewProjection;

        const auto& slot = material.baseColour;
        auto parameters = Array<float, 16> {};
        setColumn(parameters, 0, material.baseColourFactor);
        setColumn(parameters,
                  1,
                  {slot.uvTransform.row0.x,
                   slot.uvTransform.row0.y,
                   slot.uvTransform.row0.z,
                   slot.texCoord == 1 ? 1.f : 0.f});
        setColumn(parameters,
                  2,
                  {slot.uvTransform.row1.x,
                   slot.uvTransform.row1.y,
                   slot.uvTransform.row1.z,
                   0.f});
        setColumn(parameters,
                  3,
                  {masked ? material.alphaCutoff : 0.f,
                   static_cast<float>(primitive.morphTargetCount),
                   0.f,
                   0.f});
        shader.parameters = parameters;

        shader.baseColourSampler = samplerFor(model, slot);
        shader.baseColourTexture = hasTexture(model, slot)
                                       ? model.textures[slot.texture]
                                       : *model.fallbackWhiteTexture;

        if (caster.jointPalette.has_value())
            shader.jointMatrices = *caster.jointPalette;
        else
            shader.jointMatrices = *model.fallbackStorageBuffer;

        auto weights = Array<float, 16> {};

        if (hasMorphs)
        {
            auto active = selectActiveMorphTargets(caster.morphWeights,
                                                   primitive.morphTargetCount);

            for (int i = 0; i < active.size(); ++i)
            {
                weights[i] = active[i].weight;
                weights[maxActiveMorphTargets + i] =
                    static_cast<float>(active[i].target);
            }

            shader.morphDeltas = *primitive.morphDeltaBuffer;
        }
        else
        {
            shader.morphDeltas = *model.fallbackStorageBuffer;
        }

        shader.morphWeights = weights;

        pass.bind(shader, *primitive.vertexBuffer);
        ++frameDrawn.casterDraws;

        if (primitive.indexCount > 0 && primitive.indexBuffer.has_value()
            && primitive.indexBuffer->isValid())
            pass.drawIndexed(
                *primitive.indexBuffer, primitive.indexCount, primitive.indexFormat);
        else
            pass.draw(primitive.vertexCount);
    }
}

void ShadowRenderer::render(GPU::Frame& frame,
                            const GpuModel& model,
                            Span<const ShadowCaster> allCasters,
                            const SceneCamera& camera,
                            float aspectRatio,
                            const ShadowSettings& settings)
{
    frameDrawn = {};
    records.reset();
    ensureStandIns(&frame);

    if (!settings.enabled || !model.isValid())
        return;

    frameDrawn.slots = assignShadowSlots(model.lights);

    auto anyCaster = std::any_of(frameDrawn.slots.begin(),
                                 frameDrawn.slots.end(),
                                 [](const ShadowSlot& slot)
                                 { return slot.kind != ShadowKind::None; });

    if (!anyCaster)
    {
        frameDrawn.slots.clear();
        return;
    }

    auto& device = GPU::Device::shared();
    colourFormat = device.supportsRenderTarget(GPU::TextureFormat::R8Unorm)
                       ? GPU::TextureFormat::R8Unorm
                       : GPU::TextureFormat::RGBA8Unorm;

    auto kept = Vector<ShadowCaster> {};

    for (const auto& caster: allCasters)
        if (castsShadow(caster))
            kept.add(caster);

    auto casters = Span<const ShadowCaster>(kept.data(), kept.size());

    auto bounds = paddedBounds(model.bounds);
    auto& slots = frameDrawn.slots;

    if (const auto* sun =
            lightWithSlot(model.lights, slots, ShadowKind::Directional, 0))
    {
        auto cascadeSettings = CascadeSettings {};
        cascadeSettings.cascadeCount =
            std::clamp(settings.cascadeCount, 1, maxShadowCascades);
        cascadeSettings.mapSize = settings.directionalMapSize;
        cascadeSettings.maxDistance = settings.maxDistance;
        cascadeSettings.splitBlend = settings.splitBlend;

        auto cascades = fitDirectionalCascades(
            camera, aspectRatio, sun->direction, bounds, cascadeSettings);
        const auto& target =
            targetFor(cascadeTexture,
                      cascadeKey,
                      {settings.directionalMapSize, cascades.size()},
                      GPU::TextureType::TwoDArray);

        if (target.isValid())
        {
            for (int i = 0; i < cascades.size(); ++i)
                drawCasters(frame,
                            target,
                            i,
                            cascades[i].viewProjection,
                            model,
                            casters,
                            settings);

            frameDrawn.cascades = cascades;
        }
        else
        {
            dropSlots(slots, ShadowKind::Directional);
        }
    }

    auto spotCount = static_cast<int>(std::count_if(
        slots.begin(),
        slots.end(),
        [](const ShadowSlot& slot) { return slot.kind == ShadowKind::Spot; }));

    if (spotCount > 0)
    {
        const auto& target = targetFor(spotTexture,
                                       spotKey,
                                       {settings.spotMapSize, spotCount},
                                       GPU::TextureType::TwoDArray);

        for (int layer = 0; layer < spotCount && target.isValid(); ++layer)
        {
            const auto* spot =
                lightWithSlot(model.lights, slots, ShadowKind::Spot, layer);
            auto viewProjection =
                spotShadowViewProjection(*spot, localShadowRange(*spot, bounds));
            drawCasters(
                frame, target, layer, viewProjection, model, casters, settings);
            frameDrawn.spotViewProjections.add(viewProjection);
        }

        if (!target.isValid())
            dropSlots(slots, ShadowKind::Spot);
    }

    if (const auto* point = lightWithSlot(model.lights, slots, ShadowKind::Point, 0))
    {
        const auto& target = targetFor(pointTexture,
                                       pointKey,
                                       {settings.pointMapSize, 1},
                                       GPU::TextureType::Cube);

        if (target.isValid())
        {
            auto range = localShadowRange(*point, bounds);

            for (int face = 0; face < cubeFaceCount; ++face)
                drawCasters(
                    frame,
                    target,
                    face,
                    pointShadowFaceViewProjection(point->position, face, range),
                    model,
                    casters,
                    settings);

            frameDrawn.pointRange = range;
        }
        else
        {
            dropSlots(slots, ShadowKind::Point);
        }
    }

    if (frameDrawn.hasMaps())
        writeRecords(settings, camera, model.lights);
}

void ShadowRenderer::writeRecords(const ShadowSettings& settings,
                                  const SceneCamera& camera,
                                  const Vector<PunctualLight>& lights)
{
    namespace R = ShadowRecords;

    auto recordCount = static_cast<int>(R::lightSlots) + std::max(lights.size(), 1);
    auto data = Vector<float> {};
    data.resize(recordCount * recordWidth, 0.f);

    const auto& cascades = frameDrawn.cascades;
    auto directionalSize =
        static_cast<float>(std::max(settings.directionalMapSize, 1));
    auto spotSize = static_cast<float>(std::max(settings.spotMapSize, 1));
    auto pointSize = static_cast<float>(std::max(settings.pointMapSize, 1));

    putRecord(data,
              R::header,
              {static_cast<float>(cascades.size()),
               settings.normalOffset,
               settings.filterStep / directionalSize,
               settings.filterStep / spotSize});

    auto forward = camera.forward();
    putRecord(data, R::cameraForward, {forward.x, forward.y, forward.z, 0.f});

    auto ends = Vec4 {R::unusedCascadeDistance,
                      R::unusedCascadeDistance,
                      R::unusedCascadeDistance,
                      R::unusedCascadeDistance};
    auto texels = Vec4 {};

    for (int i = 0; i < std::min(cascades.size(), maxShadowCascades); ++i)
    {
        ends[i] = cascades[i].farDistance;
        texels[i] = cascades[i].texelWorldSize;
        putMatrix(data,
                  R::cascadeMatrices + 4u * static_cast<unsigned>(i),
                  cascades[i].viewProjection);
    }

    putRecord(data, R::cascadeFarDistances, ends);
    putRecord(data, R::cascadeTexelSizes, texels);

    auto spotFactors = Vec4 {};

    for (int layer = 0; layer < frameDrawn.spotViewProjections.size(); ++layer)
    {
        putMatrix(data,
                  R::spotMatrices + 4u * static_cast<unsigned>(layer),
                  frameDrawn.spotViewProjections[layer]);

        const auto* spot =
            lightWithSlot(lights, frameDrawn.slots, ShadowKind::Spot, layer);
        auto halfAngle = spotShadowFieldOfView(*spot) * 0.5f;
        spotFactors[layer] = 2.f * std::tan(halfAngle) / spotSize;
    }

    putRecord(data, R::spotTexelFactors, spotFactors);

    if (frameDrawn.pointRange.has_value())
        putRecord(data,
                  R::pointParameters,
                  {frameDrawn.pointRange->nearPlane,
                   frameDrawn.pointRange->farPlane,
                   2.f / pointSize,
                   settings.filterStep});

    for (int i = 0; i < frameDrawn.slots.size(); ++i)
        putRecord(data,
                  R::lightSlots + static_cast<unsigned>(i),
                  {slotKind(frameDrawn.slots[i].kind),
                   static_cast<float>(frameDrawn.slots[i].layer),
                   0.f,
                   0.f});

    if (!recordBuffers)
        recordBuffers = makeOwned<GPU::StreamingBuffers>(GPU::BufferUsage::Storage);

    auto bytes = static_cast<std::int64_t>(data.size()) * sizeof(float);
    records = recordBuffers->write(data.data(), bytes);
}

void ShadowRenderer::bind(PbrShader& shader, const GpuModel& model)
{
    ensureStandIns(nullptr);

    auto drawn = hasMaps();
    auto usable = [&](const std::optional<GPU::Texture>& texture, bool used)
    { return drawn && used && texture.has_value() && texture->isValid(); };

    shader.cascadeShadowMaps = usable(cascadeTexture, !frameDrawn.cascades.empty())
                                   ? *cascadeTexture
                                   : *standInArray;
    shader.spotShadowMaps =
        usable(spotTexture, !frameDrawn.spotViewProjections.empty()) ? *spotTexture
                                                                     : *standInArray;
    shader.pointShadowMap = usable(pointTexture, frameDrawn.pointRange.has_value())
                                ? *pointTexture
                                : *standInCube;

    if (drawn)
        shader.shadowData = *records;
    else
        shader.shadowData = *model.fallbackStorageBuffer;
}
} // namespace BlenderSupport::Render
