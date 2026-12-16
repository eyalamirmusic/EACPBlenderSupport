#pragma once

#include "../GpuModel.h"

#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
struct BasicLitShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::SamplerBinding> baseColourSampler;
    eacp::GPU::Uniform<eacp::GPU::Texture2D> baseColourTexture;
    eacp::GPU::Uniform<eacp::GPU::Float4x4> modelMatrix;
    eacp::GPU::Uniform<eacp::GPU::Float4x4> normalMatrix;
    eacp::GPU::Uniform<eacp::GPU::Float4x4> viewProjection;
    eacp::GPU::Uniform<eacp::GPU::Float4> baseColourFactor;
    eacp::GPU::Uniform<eacp::GPU::Float3> emissiveFactor;
    eacp::GPU::Uniform<eacp::GPU::Float3> lightDirection;
    eacp::GPU::Uniform<eacp::GPU::Float> alphaCutoff;
    eacp::GPU::Uniform<eacp::GPU::Float> useBaseColourTexture;
    eacp::GPU::Uniform<eacp::GPU::Float> useUv1;
    eacp::GPU::Uniform<eacp::GPU::Float> isUnlit;

    EACP_SHADER(baseColourSampler,
                baseColourTexture,
                modelMatrix,
                normalMatrix,
                viewProjection,
                baseColourFactor,
                emissiveFactor,
                lightDirection,
                alphaCutoff,
                useBaseColourTexture,
                useUv1,
                isUnlit)

    BasicLitShader() { compile(); }

    void define() override
    {
        using eacp::GPU::dot;
        using eacp::GPU::float3;
        using eacp::GPU::float4;
        using eacp::GPU::max;
        using eacp::GPU::mix;
        using eacp::GPU::normalize;
        using eacp::GPU::pow;
        using eacp::GPU::sample;
        using eacp::GPU::select;

        auto position = vertexInput(&GpuVertex::position);
        auto normal = vertexInput(&GpuVertex::normal);
        auto uv0 = vertexInput(&GpuVertex::uv0);
        auto uv1 = vertexInput(&GpuVertex::uv1);
        auto colour = vertexInput(&GpuVertex::colour);

        auto worldPos = modelMatrix * float4(position, 1.f);
        setPosition(viewProjection * worldPos);

        auto worldNormal = (normalMatrix * float4(normal, 0.f)).xyz();

        auto fragNormal = varying(worldNormal);
        auto fragUv0 = varying(uv0);
        auto fragUv1 = varying(uv1);
        auto fragColour = varying(colour);

        auto uv = select(useUv1 > 0.5f, fragUv1, fragUv0);
        auto sampled = sample(baseColourTexture, baseColourSampler, uv);
        auto white = float4(constant(1.f), 1.f, 1.f, 1.f);
        auto texColour = select(useBaseColourTexture > 0.5f, sampled, white);
        auto base = texColour * baseColourFactor * fragColour;

        ifThen(alphaCutoff > 0.f && base.w() < alphaCutoff, [this] { discard(); });

        auto normalLenSq = dot(fragNormal, fragNormal);
        auto fallbackUp = float3(constant(0.f), 1.f, 0.f);
        auto safeNormal =
            select(normalLenSq > 1e-8f, normalize(fragNormal), fallbackUp);
        auto orientedNormal = select(frontFacing(), safeNormal, -safeNormal);

        auto lightDir = normalize(lightDirection);
        auto ndotl = max(dot(orientedNormal, lightDir), 0.f);
        auto hemi = orientedNormal.y() * 0.5f + 0.5f;
        auto groundColor = float3(constant(0.14f), 0.15f, 0.18f);
        auto skyColor = float3(constant(0.32f), 0.35f, 0.42f);
        auto ambient = mix(groundColor, skyColor, hemi);
        auto litRgb = base.xyz() * (ambient + ndotl * 0.85f);
        auto finalLinear =
            select(isUnlit > 0.5f, base.xyz(), litRgb) + emissiveFactor;
        auto encoded = pow(max(finalLinear, 0.f), 1.f / 2.2f);

        setFragment(float4(encoded, base.w()));
    }
};
} // namespace BlenderSupport::Render
