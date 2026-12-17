#pragma once

#include "../Shaders/FullscreenTriangle.h"

#include <BlenderSupport/Common.h>
#include <eacp/Core/Maths/Constants.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
namespace IblMaths
{
using namespace eacp::GPU;

inline constexpr auto inversePi = 1.f / eacp::Maths::pi;
inline constexpr auto inverseTwoPi = 1.f / eacp::Maths::twoPi;
inline constexpr auto twoPi = eacp::Maths::twoPi;
inline constexpr auto pi = eacp::Maths::pi;

// The face direction through this fragment: the cube target's pass is one face
// at one level, and fragmentCoordinate() is that level's pixel, top-left first.
inline Float3 faceDirection(const Float4& fragment,
                            const Float& faceSize,
                            const Float3& forward,
                            const Float3& right,
                            const Float3& down)
{
    auto uv = fragment.xy() / faceSize;
    return normalize(forward + right * (uv.x() * 2.f - 1.f)
                     + down * (uv.y() * 2.f - 1.f));
}

inline Float2 hammersley(const UInt& index, const Float& count)
{
    return float2(toFloat(index) / count,
                  toFloat(reverseBits(index)) * 2.3283064365386963e-10f);
}

// The half vector around +Z for a GGX alpha squared.
inline Float3 ggxHalfVector(const Float2& xi, const Float& alphaSquared)
{
    auto azimuth = xi.x() * twoPi;
    auto cosTheta = sqrt((1.f - xi.y()) / (1.f + (alphaSquared - 1.f) * xi.y()));
    auto sinTheta = sqrt(max(1.f - cosTheta * cosTheta, 0.f));
    return float3(sinTheta * cos(azimuth), sinTheta * sin(azimuth), cosTheta);
}

inline Float smithGgxCorrelatedVisibility(const Float& nDotV,
                                          const Float& nDotL,
                                          const Float& alphaSquared)
{
    auto viewTerm =
        nDotL * sqrt(nDotV * nDotV * (1.f - alphaSquared) + alphaSquared);
    auto lightTerm =
        nDotV * sqrt(nDotL * nDotL * (1.f - alphaSquared) + alphaSquared);
    return 0.5f / max(viewTerm + lightTerm, 1e-7f);
}
} // namespace IblMaths

// Equirectangular radiance into one face of the environment cube.
struct EquirectToCubeShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::Texture2D> equirect;
    eacp::GPU::Uniform<eacp::GPU::SamplerBinding> equirectSampler;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceForward;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceRight;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceDown;
    eacp::GPU::Uniform<eacp::GPU::Float> faceSize;
    eacp::GPU::Uniform<eacp::GPU::Float> sourceLevel;

    EACP_SHADER(equirect,
                equirectSampler,
                faceForward,
                faceRight,
                faceDown,
                faceSize,
                sourceLevel)

    EquirectToCubeShader() { compile(); }

    void define() override
    {
        using namespace IblMaths;

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto direction = faceDirection(
            fragmentCoordinate(), faceSize, faceForward, faceRight, faceDown);
        auto u = 0.5f + atan2(direction.z(), direction.x()) * inverseTwoPi;
        auto v = acos(clamp(direction.y(), -1.f, 1.f)) * inversePi;
        auto radiance =
            sampleLevel(equirect, equirectSampler, float2(u, v), sourceLevel);

        setFragment(float4(radiance.xyz(), 1.f));
    }
};

// One level of one face of a cube, box-filtered from the level above in
// another cube with the same chain: each texel's centre is the corner of the
// four source texels it covers, so one linear sample there averages them, as
// generateMipmaps does. Where the device cannot generate a cube's mips (the
// web), the environment cube is built level by level this way.
struct CubeDownsampleShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::TextureCube> source;
    eacp::GPU::Uniform<eacp::GPU::SamplerBinding> sourceSampler;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceForward;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceRight;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceDown;
    eacp::GPU::Uniform<eacp::GPU::Float> faceSize;
    eacp::GPU::Uniform<eacp::GPU::Float> sourceLevel;

    EACP_SHADER(source,
                sourceSampler,
                faceForward,
                faceRight,
                faceDown,
                faceSize,
                sourceLevel)

    CubeDownsampleShader() { compile(); }

    void define() override
    {
        using namespace IblMaths;

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto direction = faceDirection(
            fragmentCoordinate(), faceSize, faceForward, faceRight, faceDown);
        auto radiance = sampleLevel(source, sourceSampler, direction, sourceLevel);

        setFragment(float4(radiance.xyz(), 1.f));
    }
};

// One level of one face of the GGX-prefiltered specular cube, importance
// sampled from the environment cube's mip chain (filtered importance sampling).
struct PrefilterShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::TextureCube> environment;
    eacp::GPU::Uniform<eacp::GPU::SamplerBinding> environmentSampler;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceForward;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceRight;
    eacp::GPU::Uniform<eacp::GPU::Float3> faceDown;
    eacp::GPU::Uniform<eacp::GPU::Float> faceSize;
    eacp::GPU::Uniform<eacp::GPU::Float> roughness;
    eacp::GPU::Uniform<eacp::GPU::Float> sourceFaceSize;
    eacp::GPU::Uniform<eacp::GPU::Float> sourceMaxLevel;
    eacp::GPU::Uniform<eacp::GPU::UInt> sampleCount;

    EACP_SHADER(environment,
                environmentSampler,
                faceForward,
                faceRight,
                faceDown,
                faceSize,
                roughness,
                sourceFaceSize,
                sourceMaxLevel,
                sampleCount)

    PrefilterShader() { compile(); }

    void define() override
    {
        using namespace IblMaths;

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto normal = faceDirection(
            fragmentCoordinate(), faceSize, faceForward, faceRight, faceDown);
        auto zAxis = float3(constant(0.f), 0.f, 1.f);
        auto xAxis = float3(constant(1.f), 0.f, 0.f);
        auto up = select(abs(normal.z()) < 0.999f, zAxis, xAxis);
        auto tangent = normalize(cross(up, normal));
        auto bitangent = cross(normal, tangent);

        auto alpha = max(roughness * roughness, 1e-3f);
        auto alphaSquared = alpha * alpha;
        auto count = toFloat(sampleCount);
        auto texelSolidAngle = 4.f * pi / (6.f * sourceFaceSize * sourceFaceSize);
        auto footprintLevel = max(log2(sourceFaceSize / faceSize), 0.f);

        auto radiance = var(float3(constant(0.f), 0.f, 0.f));
        auto weight = var(constant(0.f));
        auto index = var(0u);

        auto next = [&] { index += 1u; };
        auto accumulate = [&]
        {
            auto local = ggxHalfVector(hammersley(index.get(), count), alphaSquared);
            auto half =
                tangent * local.x() + bitangent * local.y() + normal * local.z();
            auto light = half * (2.f * local.z()) - normal;
            auto nDotL = dot(normal, light);

            auto gather = [&]
            {
                auto nDotH = local.z();
                auto denominator = nDotH * nDotH * (alphaSquared - 1.f) + 1.f;
                auto distribution = alphaSquared / (pi * denominator * denominator);
                auto pdf = distribution * 0.25f;
                auto sampleSolidAngle = 1.f / max(count * pdf, 1e-7f);
                auto lobeLevel =
                    0.5f * log2(sampleSolidAngle / texelSolidAngle) + 1.f;
                auto level =
                    clamp(max(lobeLevel, footprintLevel), 0.f, sourceMaxLevel);
                auto texel =
                    sampleLevel(environment, environmentSampler, light, level);

                radiance += texel.xyz() * nDotL;
                weight += nDotL;
            };

            ifThen(nDotL > 0.f, gather);
        };

        forLoop(index.get() < sampleCount, next, accumulate);

        setFragment(float4(radiance.get() / max(weight.get(), 1e-6f), 1.f));
    }
};

// The split-sum BRDF table: x is n . v, y is perceptual roughness, both at the
// texel centre, and the texel holds (scale, bias) for F0 * scale + F90 * bias.
// fragmentCoordinate() counts rows from the top, and a texture coordinate's v
// does too, so roughness 0 is the top row and sampling it at
// uv = (n . v, roughness) reads the texel this pass wrote for that pair.
struct BrdfLutShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::Float> lutSize;
    eacp::GPU::Uniform<eacp::GPU::UInt> sampleCount;

    EACP_SHADER(lutSize, sampleCount)

    BrdfLutShader() { compile(); }

    void define() override
    {
        using namespace IblMaths;

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto uv = fragmentCoordinate().xy() / lutSize;
        auto nDotV = uv.x();
        auto alpha = uv.y() * uv.y();
        auto alphaSquared = alpha * alpha;
        auto view = float3(sqrt(max(1.f - nDotV * nDotV, 0.f)), 0.f, nDotV);
        auto count = toFloat(sampleCount);

        auto scale = var(constant(0.f));
        auto bias = var(constant(0.f));
        auto index = var(0u);

        auto next = [&] { index += 1u; };
        auto accumulate = [&]
        {
            auto half = ggxHalfVector(hammersley(index.get(), count), alphaSquared);
            auto vDotH = max(dot(view, half), 0.f);
            auto light = half * (2.f * vDotH) - view;
            auto nDotL = light.z();
            auto nDotH = half.z();

            auto gather = [&]
            {
                auto visibility =
                    smithGgxCorrelatedVisibility(nDotV, nDotL, alphaSquared);
                auto sampleWeight = 4.f * visibility * vDotH * nDotL / nDotH;
                auto grazing = clamp(1.f - vDotH, 0.f, 1.f);
                auto grazingSquared = grazing * grazing;
                auto fresnel = grazingSquared * grazingSquared * grazing;
                scale += (1.f - fresnel) * sampleWeight;
                bias += fresnel * sampleWeight;
            };

            ifThen(nDotL > 0.f && nDotH > 0.f, gather);
        };

        forLoop(index.get() < sampleCount, next, accumulate);

        setFragment(float4(scale.get() / count, bias.get() / count, 0.f, 1.f));
    }
};
} // namespace BlenderSupport::Render
