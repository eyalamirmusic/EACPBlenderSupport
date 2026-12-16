#include "SpecularBrdf.h"

#include <eacp/Core/Maths/Constants.h>

#include <algorithm>
#include <cmath>

namespace BlenderSupport
{
using eacp::Maths::pi;
using eacp::Maths::twoPi;

namespace
{
std::uint32_t reversedBits(std::uint32_t bits)
{
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return bits;
}
} // namespace

Vec2 hammersley(std::uint32_t index, std::uint32_t count)
{
    auto first = static_cast<float>(index) / static_cast<float>(count);
    auto second = static_cast<float>(reversedBits(index)) * 2.3283064365386963e-10f;
    return {first, second};
}

Vec3 importanceSampleGgx(const Vec2& xi, float roughness)
{
    auto alpha = roughness * roughness;
    auto azimuth = twoPi * xi.x;
    auto cosTheta = std::sqrt((1.f - xi.y) / (1.f + (alpha * alpha - 1.f) * xi.y));
    auto sinTheta = std::sqrt(std::max(0.f, 1.f - cosTheta * cosTheta));
    return {sinTheta * std::cos(azimuth), sinTheta * std::sin(azimuth), cosTheta};
}

float ggxDistribution(float nDotH, float roughness)
{
    auto alpha = roughness * roughness;
    auto alphaSquared = alpha * alpha;
    auto denominator = nDotH * nDotH * (alphaSquared - 1.f) + 1.f;
    return alphaSquared / (pi * denominator * denominator);
}

float smithGgxCorrelatedVisibility(float nDotV, float nDotL, float roughness)
{
    auto alpha = roughness * roughness;
    auto alphaSquared = alpha * alpha;
    auto viewTerm =
        nDotL * std::sqrt(nDotV * nDotV * (1.f - alphaSquared) + alphaSquared);
    auto lightTerm =
        nDotV * std::sqrt(nDotL * nDotL * (1.f - alphaSquared) + alphaSquared);
    auto sum = viewTerm + lightTerm;
    return sum > 0.f ? 0.5f / sum : 0.f;
}

Vec2 integrateSpecularBrdf(float nDotV, float roughness, int sampleCount)
{
    auto view = Vec3 {std::sqrt(std::max(0.f, 1.f - nDotV * nDotV)), 0.f, nDotV};
    auto scale = 0.f;
    auto bias = 0.f;
    auto count = static_cast<std::uint32_t>(std::max(sampleCount, 1));

    for (auto i = 0u; i < count; ++i)
    {
        auto half = importanceSampleGgx(hammersley(i, count), roughness);
        auto light = half * (2.f * dot(view, half)) - view;
        auto nDotL = light.z;
        auto nDotH = std::max(half.z, 0.f);
        auto vDotH = std::max(dot(view, half), 0.f);

        if (nDotL <= 0.f || nDotH <= 0.f)
            continue;

        auto visibility = smithGgxCorrelatedVisibility(nDotV, nDotL, roughness);
        auto weight = 4.f * visibility * vDotH * nDotL / nDotH;
        auto fresnel = std::pow(1.f - vDotH, 5.f);
        scale += (1.f - fresnel) * weight;
        bias += fresnel * weight;
    }

    return Vec2 {scale, bias} / static_cast<float>(count);
}
} // namespace BlenderSupport
