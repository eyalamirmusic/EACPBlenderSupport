#pragma once

#include "../Deformation.h"
#include "../Environment/ShIrradiance.h"
#include "../GpuModel.h"
#include "../Shadows/ShadowLayout.h"
#include "InstanceTransform.h"

#include <eacp/GPU/GPU.h>

#include <numbers>

namespace BlenderSupport::Render
{
inline GPU::Float componentOf(const GPU::Float4& value, int index)
{
    switch (index)
    {
        case 0:
            return value.x();
        case 1:
            return value.y();
        case 2:
            return value.z();
        default:
            return value.w();
    }
}

// One punctual light as PbrShader reads it. kind is 0 directional, 1 point,
// 2 spot; direction is the way the light travels; colour is linear and
// intensity in glTF units (lux, or candela for point and spot); range 0 is
// unlimited; the spot cone is saturate(cos * spotScale + spotOffset)^2.
struct LightRecord
{
    GPU::Float3 position;
    GPU::Float range;
    GPU::Float3 direction;
    GPU::Float kind;
    GPU::Float3 colour;
    GPU::Float intensity;
    GPU::Float spotScale;
    GPU::Float spotOffset;

    EACP_SHADER_STRUCT(LightRecord,
                       position,
                       range,
                       direction,
                       kind,
                       colour,
                       intensity,
                       spotScale,
                       spotOffset)
};

// glTF metallic-roughness shading, following the Khronos glTF-Sample-Renderer:
// Lambert diffuse, GGX distribution, Smith height-correlated visibility and
// Schlick Fresnel (f90 = 1), punctual lights from a buffer and an ambient term
// from nine SH coefficients plus an optional prefiltered specular cube and
// BRDF table (see PbrEnvironment). The output is linear HDR radiance unless
// the encodeForDisplay override asks for a clamped gamma encode.
//
// Texture slots: 0-4 the samplers and 5-9 the textures of base colour,
// metallic-roughness, normal, occlusion and emissive, 10 the specular cube,
// 11 the BRDF table. The samplers come first so they stay in the slots D3D12
// gives a per-bind sampler (0 to 7); the cube and the table sample through
// their declared TextureSampling (linear, clamped, linear mips), which every
// backend serves from its fixed samplers, so they need no sampler slot.
struct PbrShader final : GPU::ShaderProgram
{
    GPU::Uniform<GPU::SamplerBinding> baseColourSampler;
    GPU::Uniform<GPU::SamplerBinding> metallicRoughnessSampler;
    GPU::Uniform<GPU::SamplerBinding> normalSampler;
    GPU::Uniform<GPU::SamplerBinding> occlusionSampler;
    GPU::Uniform<GPU::SamplerBinding> emissiveSampler;
    GPU::Uniform<GPU::Texture2D> baseColourTexture;
    GPU::Uniform<GPU::Texture2D> metallicRoughnessTexture;
    GPU::Uniform<GPU::Texture2D> normalTexture;
    GPU::Uniform<GPU::Texture2D> occlusionTexture;
    GPU::Uniform<GPU::Texture2D> emissiveTexture;
    GPU::Uniform<GPU::TextureCube> specularEnvironment;
    GPU::Uniform<GPU::Texture2D> brdfLut;
    GPU::Uniform<GPU::StructInputBuffer<LightRecord>> lights;

    GPU::Uniform<GPU::Float4x4> modelMatrix;
    GPU::Uniform<GPU::Float4x4> normalMatrix;
    GPU::Uniform<GPU::Float4x4> viewProjection;
    GPU::Uniform<GPU::Float3> cameraPosition;

    // Skinning (the hasSkinning variant): jointMatrices holds the draw's
    // palette, each joint matrix as four float4 columns, and the vertex
    // blends its four influences. Morphing (hasMorphTargets): morphDeltas is
    // the primitive's GpuMorphDelta buffer and morphWeights carries up to
    // maxActiveMorphTargets (weight, target) pairs: columns 0-1 the weights,
    // columns 2-3 the target indices, unused slots at weight 0. Morphs apply
    // before skinning, and both before modelMatrix: the palette is relative
    // to the skinned mesh node (see ModelDeformation::skinPalettes).
    GPU::Uniform<GPU::InputBuffer> jointMatrices;
    GPU::Uniform<GPU::InputBuffer> morphDeltas;
    GPU::Uniform<GPU::Float4x4> morphWeights;

    // EACP_SHADER takes at most 27 members, so the per-draw scalars travel
    // packed into matrix columns (see PbrBinding.cpp for the CPU side):
    // materialParameters: [0] base colour factor, [1] (metallic, roughness,
    //   normal scale, occlusion strength), [2] emissive factor in xyz and the
    //   alpha cutoff in w (0 unless masked), [3].x the morph target count.
    // uvRow0s / uvRow1s: columns 0-3 are the base colour, metallic-roughness,
    //   normal and occlusion UvTransform rows in xyz; uvRow0s[i].w is the
    //   texCoord set (0 or 1). emissiveUv: [0] row 0 with texCoord in w, [1] row 1.
    // irradianceShA / irradianceShB: IrradianceSH coefficients 0-3 and 4-7 in
    //   the columns' xyz, already scaled by the environment intensity;
    //   coefficient 8 is (A[0].w, A[1].w, A[2].w), A[3].w is the specular
    //   cube's highest mip level and B[0].w the environment intensity.
    GPU::Uniform<GPU::Float4x4> materialParameters;
    GPU::Uniform<GPU::Float4x4> uvRow0s;
    GPU::Uniform<GPU::Float4x4> uvRow1s;
    GPU::Uniform<GPU::Float2x4> emissiveUv;
    GPU::Uniform<GPU::UInt> lightCount;
    GPU::Uniform<GPU::Float4x4> irradianceShA;
    GPU::Uniform<GPU::Float4x4> irradianceShB;

    // Shadows (the hasShadows variant), texture slots 12-14: the directional
    // cascades, the spot lights' layers and one point light's cube, all depth
    // planes read through a LessEqual comparison, plus the frame's
    // ShadowRecords buffer saying which light reads which map and how.
    GPU::Uniform<GPU::TextureDepth2DArray> cascadeShadowMaps;
    GPU::Uniform<GPU::TextureDepth2DArray> spotShadowMaps;
    GPU::Uniform<GPU::TextureDepthCube> pointShadowMap;
    GPU::Uniform<GPU::InputBuffer> shadowData;

    // EACP_SHADER's list stops at 27 members, so the reflection is written
    // out as two lists, the shadow members after the rest so every slot the
    // others had stays where it was.
    void reflectMembers(eacp::GPU::ShaderVisitor& visitor) override
    {
        reflectSurfaceMembers(visitor);
        EACP_GPU_FIELDS(
            visitor, cascadeShadowMaps, spotShadowMaps, pointShadowMap, shadowData)
    }

    void reflectSurfaceMembers(eacp::GPU::ShaderVisitor& visitor) {
        EACP_GPU_FIELDS(visitor,
                        baseColourSampler,
                        metallicRoughnessSampler,
                        normalSampler,
                        occlusionSampler,
                        emissiveSampler,
                        baseColourTexture,
                        metallicRoughnessTexture,
                        normalTexture,
                        occlusionTexture,
                        emissiveTexture,
                        specularEnvironment,
                        brdfLut,
                        lights,
                        jointMatrices,
                        morphDeltas,
                        morphWeights,
                        modelMatrix,
                        normalMatrix,
                        viewProjection,
                        cameraPosition,
                        materialParameters,
                        uvRow0s,
                        uvRow1s,
                        emissiveUv,
                        lightCount,
                        irradianceShA,
                        irradianceShB)}

    PbrShader()
    {
        auto smoothClamped = GPU::TextureSampling {GPU::TextureFilter::Linear,
                                                   GPU::TextureAddressMode::Clamp};
        specularEnvironment.sampling = smoothClamped;
        brdfLut.sampling = smoothClamped;

        auto shadowCompare = GPU::TextureSampling {GPU::TextureFilter::Linear,
                                                   GPU::TextureAddressMode::Clamp,
                                                   GPU::TextureCompare::LessEqual};
        cascadeShadowMaps.sampling = shadowCompare;
        spotShadowMaps.sampling = shadowCompare;
        pointShadowMap.sampling = shadowCompare;
        compile();
    }

    void define() override
    {
        using eacp::GPU::abs;
        using eacp::GPU::Bool;
        using eacp::GPU::clamp;
        using eacp::GPU::cross;
        using eacp::GPU::dot;
        using eacp::GPU::exp2;
        using eacp::GPU::Float;
        using eacp::GPU::float2;
        using eacp::GPU::Float3;
        using eacp::GPU::float3;
        using eacp::GPU::Float4;
        using eacp::GPU::float4;
        using eacp::GPU::max;
        using eacp::GPU::min;
        using eacp::GPU::normalize;
        using eacp::GPU::pow;
        using eacp::GPU::reflect;
        using eacp::GPU::rsqrt;
        using eacp::GPU::sample;
        using eacp::GPU::sampleCompareLevel;
        using eacp::GPU::sampleLevel;
        using eacp::GPU::select;
        using eacp::GPU::sqrt;
        using eacp::GPU::toInt;
        using eacp::GPU::toUInt;
        constexpr auto pi = std::numbers::pi_v<float>;

        auto hasBaseColourMap =
            overrideConstant<Bool>("hasBaseColourTexture", false);
        auto hasMetallicRoughnessMap =
            overrideConstant<Bool>("hasMetallicRoughnessTexture", false);
        auto hasNormalMap = overrideConstant<Bool>("hasNormalTexture", false);
        auto hasOcclusionMap = overrideConstant<Bool>("hasOcclusionTexture", false);
        auto hasEmissiveMap = overrideConstant<Bool>("hasEmissiveTexture", false);
        auto isUnlit = overrideConstant<Bool>("unlit", false);
        auto hasSpecularIbl =
            overrideConstant<Bool>("hasSpecularEnvironment", false);
        auto encodeForDisplay = overrideConstant<Bool>("encodeForDisplay", false);
        auto hasSkinning = overrideConstant<Bool>("hasSkinning", false);
        auto hasMorphTargets = overrideConstant<Bool>("hasMorphTargets", false);
        auto hasShadows = overrideConstant<Bool>("hasShadows", false);

        auto restPosition = vertexInput(&GpuVertex::position);
        auto restNormal = vertexInput(&GpuVertex::normal);
        auto restTangent = vertexInput(&GpuVertex::tangent);
        auto uv0 = vertexInput(&GpuVertex::uv0);
        auto uv1 = vertexInput(&GpuVertex::uv1);
        auto colour = vertexInput(&GpuVertex::colour);
        auto joints = vertexInput(&GpuVertex::joints);
        auto jointWeights = vertexInput(&GpuVertex::weights);
        auto instance = pullInstanceTransform(
            overrideConstant<Bool>("hasInstances", false),
            [this](auto field) { return instanceInput(field, instanceBufferSlot); });

        auto morphTargetCount = toUInt(materialParameters[3].x());
        auto morphDelta = [&](int slot, unsigned attribute)
        {
            auto target = toUInt(componentOf(morphWeights[2 + slot / 4], slot % 4));
            auto record = (vertexId() * morphTargetCount + target) * 3u + attribute;
            return morphDeltas.read4(record).xyz()
                   * componentOf(morphWeights[slot / 4], slot % 4);
        };
        auto morphed = [&](const Float3& rest, unsigned attribute)
        {
            auto sum = morphDelta(0, attribute);

            for (int slot = 1; slot < maxActiveMorphTargets; ++slot)
                sum = sum + morphDelta(slot, attribute);

            return select(hasMorphTargets, rest + sum, rest);
        };

        auto jointColumn = [&](const GPU::UInt& joint, unsigned column)
        { return jointMatrices.read4(joint * 4u + column); };
        auto skinColumn = [&](unsigned column)
        {
            return jointColumn(joints.x(), column) * jointWeights.x()
                   + jointColumn(joints.y(), column) * jointWeights.y()
                   + jointColumn(joints.z(), column) * jointWeights.z()
                   + jointColumn(joints.w(), column) * jointWeights.w();
        };
        auto skinX = skinColumn(0u);
        auto skinY = skinColumn(1u);
        auto skinZ = skinColumn(2u);
        auto skinW = skinColumn(3u);
        auto skinDirection = [&](const Float3& d)
        { return (skinX * d.x() + skinY * d.y() + skinZ * d.z()).xyz(); };
        auto skinPoint = [&](const Float3& p)
        { return (skinX * p.x() + skinY * p.y() + skinZ * p.z() + skinW).xyz(); };

        auto morphedPosition = morphed(restPosition, 0u);
        auto morphedNormal = morphed(restNormal, 1u);
        auto morphedTangent = morphed(restTangent.xyz(), 2u);

        auto position =
            select(hasSkinning, skinPoint(morphedPosition), morphedPosition);
        auto normal =
            select(hasSkinning, skinDirection(morphedNormal), morphedNormal);
        auto tangent = float4(
            select(hasSkinning, skinDirection(morphedTangent), morphedTangent),
            restTangent.w());

        auto worldPosition = modelMatrix * float4(instance.point(position), 1.f);
        setPosition(viewProjection * worldPosition);

        auto localBitangent = cross(normal, tangent.xyz()) * tangent.w();

        auto fragPosition = varying(worldPosition.xyz());
        auto fragNormal =
            varying((normalMatrix * float4(instance.normal(normal), 0.f)).xyz());
        auto fragTangent = varying(
            (modelMatrix * float4(instance.direction(tangent.xyz()), 0.f)).xyz());
        auto fragBitangent = varying(
            (modelMatrix * float4(instance.direction(localBitangent), 0.f)).xyz());
        auto fragUv0 = varying(uv0);
        auto fragUv1 = varying(uv1);
        auto fragColour = varying(colour);

        auto baseColourFactor = materialParameters[0];
        auto scalarFactors = materialParameters[1];
        auto metallicFactor = scalarFactors.x();
        auto roughnessFactor = scalarFactors.y();
        auto normalScale = scalarFactors.z();
        auto occlusionStrength = scalarFactors.w();
        auto emissiveFactor = materialParameters[2].xyz();
        auto alphaCutoff = materialParameters[2].w();

        const auto& shLow = irradianceShA;
        const auto& shHigh = irradianceShB;
        auto shLast = float4(shLow[0].w(), shLow[1].w(), shLow[2].w(), 0.f);
        auto irradianceSh = Array<Float4, shCoefficientCount> {shLow[0],
                                                               shLow[1],
                                                               shLow[2],
                                                               shLow[3],
                                                               shHigh[0],
                                                               shHigh[1],
                                                               shHigh[2],
                                                               shHigh[3],
                                                               shLast};
        auto specularMaxLevel = shLow[3].w();
        auto environmentIntensity = shHigh[0].w();

        auto uvFor = [&](const GPU::Float4& row0, const GPU::Float4& row1)
        {
            auto uv = select(row0.w() > 0.5f, fragUv1, fragUv0);
            auto homogeneous = float3(uv, 1.f);
            return float2(dot(row0.xyz(), homogeneous),
                          dot(row1.xyz(), homogeneous));
        };

        auto white = float4(constant(1.f), 1.f, 1.f, 1.f);

        auto baseUv = uvFor(uvRow0s[0], uvRow1s[0]);
        auto baseSample =
            select(hasBaseColourMap,
                   sample(baseColourTexture, baseColourSampler, baseUv),
                   white);
        auto base = baseSample * baseColourFactor * fragColour;

        auto alphaMasked = alphaCutoff > 0.f;
        ifThen(alphaMasked && base.w() < alphaCutoff, [this] { discard(); });
        auto alpha = select(alphaMasked, constant(1.f), base.w());

        auto mrUv = uvFor(uvRow0s[1], uvRow1s[1]);
        auto mrSample =
            select(hasMetallicRoughnessMap,
                   sample(metallicRoughnessTexture, metallicRoughnessSampler, mrUv),
                   white);
        auto roughness = clamp(roughnessFactor * mrSample.y(), 0.03f, 1.f);
        auto metallic = clamp(metallicFactor * mrSample.z(), 0.f, 1.f);

        auto occlusionUv = uvFor(uvRow0s[3], uvRow1s[3]);
        auto occlusionSample =
            select(hasOcclusionMap,
                   sample(occlusionTexture, occlusionSampler, occlusionUv),
                   white);
        auto occlusion = 1.f + occlusionStrength * (occlusionSample.x() - 1.f);

        auto emissiveTexCoords = uvFor(emissiveUv[0], emissiveUv[1]);
        auto emissiveSample =
            select(hasEmissiveMap,
                   sample(emissiveTexture, emissiveSampler, emissiveTexCoords),
                   white);
        auto emissive = emissiveFactor * emissiveSample.xyz();

        auto upAxis = float3(constant(0.f), 1.f, 0.f);
        auto faceSign = select(frontFacing(), constant(1.f), constant(-1.f));
        auto geometricNormal = select(dot(fragNormal, fragNormal) > 1e-12f,
                                      normalize(fragNormal),
                                      upAxis)
                               * faceSign;
        auto surfaceTangent = fragTangent * faceSign;
        auto surfaceBitangent = fragBitangent * faceSign;
        auto tangentFrameUsable =
            dot(surfaceTangent, surfaceTangent) > 1e-12f
            && dot(surfaceBitangent, surfaceBitangent) > 1e-12f;

        auto normalUv = uvFor(uvRow0s[2], uvRow1s[2]);
        auto encodedNormal =
            sample(normalTexture, normalSampler, normalUv).xyz() * 2.f - 1.f;
        auto tangentNormal =
            float3(encodedNormal.xy() * normalScale, encodedNormal.z());
        auto mappedNormal =
            normalize(normalize(surfaceTangent) * tangentNormal.x()
                      + normalize(surfaceBitangent) * tangentNormal.y()
                      + geometricNormal * tangentNormal.z());
        auto n = select(
            hasNormalMap && tangentFrameUsable, mappedNormal, geometricNormal);

        auto v = normalize(cameraPosition - fragPosition);
        auto nDotV = clamp(dot(n, v), 1e-4f, 1.f);

        auto baseRgb = base.xyz();
        auto diffuseColour = baseRgb * (1.f - metallic);
        auto f0 = float3(constant(0.04f), 0.04f, 0.04f) * (1.f - metallic)
                  + baseRgb * metallic;
        auto alphaRoughness = roughness * roughness;
        auto alphaSquared = alphaRoughness * alphaRoughness;

        auto shadowRecord = [&](const GPU::UInt& index)
        { return shadowData.read4(index); };
        auto recordAt = [&](unsigned index)
        { return shadowRecord(unsignedInteger(index)); };
        auto transformedBy = [&](const GPU::UInt& firstColumn, const Float3& p)
        {
            return shadowRecord(firstColumn) * p.x()
                   + shadowRecord(firstColumn + 1u) * p.y()
                   + shadowRecord(firstColumn + 2u) * p.z()
                   + shadowRecord(firstColumn + 3u);
        };
        auto componentAt = [&](const Float4& values, const Float& index)
        {
            return select(index < 0.5f,
                          values.x(),
                          select(index < 1.5f,
                                 values.y(),
                                 select(index < 2.5f, values.z(), values.w())));
        };
        auto shadowUv = [&](const Float4& clip)
        { return float2(clip.x() * 0.5f + 0.5f, 0.5f - clip.y() * 0.5f); };
        auto filteredCompare = [&](const GPU::Uniform<GPU::TextureDepth2DArray>& map,
                                   const GPU::Float2& uv,
                                   const GPU::UInt& layer,
                                   const Float& reference,
                                   const Float& step)
        {
            auto sum = constant(0.f);

            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x)
                {
                    auto offset = float2(constant(static_cast<float>(x)),
                                         static_cast<float>(y))
                                  * step;
                    sum = sum
                          + sampleCompareLevel(
                              map, uv + offset, toInt(layer), reference);
                }

            return sum * (1.f / 9.f);
        };
        auto majorAxis = [&](const Float3& d)
        { return max(abs(d.x()), max(abs(d.y()), abs(d.z()))); };

        auto shadowHeader = [&] { return recordAt(ShadowRecords::header); };
        auto normalOffsetBy = [&](const Float& texelWorldSize)
        {
            return fragPosition
                   + geometricNormal * (shadowHeader().y() * texelWorldSize);
        };

        auto cascadeShadow = [&]
        {
            auto header = shadowHeader();
            auto forward = recordAt(ShadowRecords::cameraForward).xyz();
            auto viewDepth = dot(fragPosition - cameraPosition, forward);
            auto ends = recordAt(ShadowRecords::cascadeFarDistances);
            auto beyond = [&](const Float& end)
            { return select(viewDepth > end, constant(1.f), constant(0.f)); };
            auto cascade = beyond(ends.x()) + beyond(ends.y()) + beyond(ends.z())
                           + beyond(ends.w());
            auto texelWorldSize =
                componentAt(recordAt(ShadowRecords::cascadeTexelSizes), cascade);
            auto layer = toUInt(min(cascade, constant(3.f)));
            auto clip = transformedBy(unsignedInteger(ShadowRecords::cascadeMatrices)
                                          + layer * 4u,
                                      normalOffsetBy(texelWorldSize));
            auto lit = filteredCompare(cascadeShadowMaps,
                                       shadowUv(clip),
                                       layer,
                                       min(clip.z(), constant(1.f)),
                                       header.z());
            return select(cascade < header.x(), lit, constant(1.f));
        };

        auto spotShadow =
            [&](const Float& layerIndex, const Float3& origin, const Float3& axis)
        {
            auto header = shadowHeader();
            auto distance = max(dot(fragPosition - origin, axis), 1e-3f);
            auto texelWorldSize =
                componentAt(recordAt(ShadowRecords::spotTexelFactors), layerIndex)
                * distance;
            auto layer = toUInt(layerIndex);
            auto clip = transformedBy(unsignedInteger(ShadowRecords::spotMatrices)
                                          + layer * 4u,
                                      normalOffsetBy(texelWorldSize));
            auto w = max(clip.w(), 1e-6f);
            auto projected = float4(clip.xyz() / w, 1.f);
            auto lit = filteredCompare(spotShadowMaps,
                                       shadowUv(projected),
                                       layer,
                                       min(projected.z(), constant(1.f)),
                                       header.w());
            return select(clip.w() > 0.f, lit, constant(1.f));
        };

        auto pointShadow = [&](const Float3& origin)
        {
            auto parameters = recordAt(ShadowRecords::pointParameters);
            auto nearPlane = parameters.x();
            auto farPlane = parameters.y();
            auto texelPerDistance = parameters.z();
            auto unbiased = majorAxis(fragPosition - origin);
            auto toFragment = normalOffsetBy(texelPerDistance * unbiased) - origin;
            auto major = max(majorAxis(toFragment), 1e-4f);
            auto reference =
                farPlane * (major - nearPlane) / ((farPlane - nearPlane) * major);
            auto spread = texelPerDistance * parameters.w() * major;
            auto tap = [&](float x, float y, float z)
            {
                auto offset = float3(constant(x), y, z) * spread;
                return sampleCompareLevel(
                    pointShadowMap, toFragment + offset, min(reference, 1.f));
            };

            return (tap(1.f, 1.f, 1.f) + tap(-1.f, -1.f, 1.f) + tap(1.f, -1.f, -1.f)
                    + tap(-1.f, 1.f, -1.f))
                   * 0.25f;
        };

        auto lightVisibility =
            [&](const GPU::UInt& index, const Float3& origin, const Float3& axis)
        {
            auto slot =
                shadowRecord(unsignedInteger(ShadowRecords::lightSlots) + index);
            auto kind = slot.x();
            auto visibility = var(constant(1.f));

            ifThen(kind > 0.5f && kind < 1.5f,
                   [&] { visibility = cascadeShadow(); });
            ifThen(kind > 1.5f && kind < 2.5f,
                   [&] { visibility = spotShadow(slot.y(), origin, axis); });
            ifThen(kind > 2.5f, [&] { visibility = pointShadow(origin); });

            return visibility.get();
        };

        auto direct = var(float3(constant(0.f), 0.f, 0.f));
        auto lightIndex = var(0u);

        auto shadeLight = [&]
        {
            auto light = lights[lightIndex.get()];
            auto isDirectional = light.kind < 0.5f;
            auto toLight = select(
                isDirectional, -light.direction, light.position - fragPosition);
            auto distanceSquared = max(dot(toLight, toLight), 1e-8f);
            auto l = toLight * rsqrt(distanceSquared);

            auto rangeRatio = sqrt(distanceSquared) / max(light.range, 1e-4f);
            auto rangeRatioSquared = rangeRatio * rangeRatio;
            auto rangeWindow =
                clamp(1.f - rangeRatioSquared * rangeRatioSquared, 0.f, 1.f);
            auto windowed = select(light.range > 0.f, rangeWindow, constant(1.f));
            auto distanceAttenuation =
                select(isDirectional, constant(1.f), windowed / distanceSquared);
            auto cone =
                clamp(dot(light.direction, -l) * light.spotScale + light.spotOffset,
                      0.f,
                      1.f);
            auto attenuation = distanceAttenuation * cone * cone;

            auto h = normalize(l + v);
            auto nDotL = clamp(dot(n, l), 0.f, 1.f);
            auto nDotH = clamp(dot(n, h), 0.f, 1.f);
            auto vDotH = clamp(dot(v, h), 0.f, 1.f);

            auto fresnel = f0 + (1.f - f0) * pow(1.f - vDotH, 5.f);

            auto smithV =
                nDotL * sqrt(nDotV * nDotV * (1.f - alphaSquared) + alphaSquared);
            auto smithL =
                nDotV * sqrt(nDotL * nDotL * (1.f - alphaSquared) + alphaSquared);
            auto visibility = 0.5f / max(smithV + smithL, 1e-8f);

            auto lobe = nDotH * nDotH * (alphaSquared - 1.f) + 1.f;
            auto distribution = alphaSquared / (pi * lobe * lobe);

            auto diffuse = (1.f - fresnel) * diffuseColour * (1.f / pi);
            auto specular = fresnel * (visibility * distribution);
            auto radiance = light.colour * (light.intensity * attenuation);

            auto reflectedLight = var(radiance * nDotL * (diffuse + specular));

            ifThen(hasShadows,
                   [&]
                   {
                       reflectedLight = reflectedLight.get()
                                        * lightVisibility(lightIndex.get(),
                                                          light.position,
                                                          light.direction);
                   });

            direct += reflectedLight.get();
            lightIndex += 1u;
        };

        loop(lightIndex.get() < lightCount, shadeLight);

        auto ambientRadiance = [&](const Float3& d)
        { return max(evaluateIrradianceSH(irradianceSh, d), 0.f); };

        auto reflected = reflect(-v, n);

        auto smoothness = 1.f - roughness;
        auto fresnelRoughness =
            f0
            + (max(float3(smoothness, smoothness, smoothness), f0) - f0)
                  * pow(1.f - nDotV, 5.f);
        auto table = sampleLevel(brdfLut, float2(nDotV, roughness), 0.f).xy();
        auto prefilterLevel = roughness * specularMaxLevel;
        auto prefiltered =
            sampleLevel(specularEnvironment, reflected, prefilterLevel).xyz()
            * environmentIntensity;
        auto iblSpecular = prefiltered * (fresnelRoughness * table.x() + table.y());

        auto fitLow = float4(constant(-1.f), -0.0275f, -0.572f, 0.022f);
        auto fitHigh = float4(constant(1.f), 0.0425f, 1.04f, -0.04f);
        auto fit = fitLow * roughness + fitHigh;
        auto fitBias =
            min(fit.x() * fit.x(), exp2(-9.28f * nDotV)) * fit.x() + fit.y();
        auto fitTable = float2(constant(-1.04f), 1.04f) * fitBias + fit.zw();
        auto shSpecular =
            ambientRadiance(reflected) * (f0 * fitTable.x() + fitTable.y());

        auto ambientSpecular = select(hasSpecularIbl, iblSpecular, shSpecular);
        auto ambientDiffuse = ambientRadiance(n) * diffuseColour;
        auto ambient = (ambientDiffuse + ambientSpecular) * occlusion;

        auto lit = direct.get() + ambient + emissive;
        auto linear = select(isUnlit, baseRgb, lit);
        auto displayed = pow(clamp(linear, 0.f, 1.f), 1.f / 2.2f);
        auto output = select(encodeForDisplay, displayed, linear);

        setFragment(float4(output, alpha));
    }
};
} // namespace BlenderSupport::Render
