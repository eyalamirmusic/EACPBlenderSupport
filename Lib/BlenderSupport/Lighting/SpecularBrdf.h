#pragma once

#include "../Common.h"

#include <cstdint>

namespace BlenderSupport
{
// CPU references for the split-sum image-based specular term: the glTF BRDF
// (GGX distribution, height-correlated Smith visibility, Schlick Fresnel),
// sampled the way the GPU bake samples it. Roughness is glTF's perceptual
// roughness; alpha is its square.

Vec2 hammersley(std::uint32_t index, std::uint32_t count);

// A half vector around +Z, distributed as GGX's D(h) (n . h).
Vec3 importanceSampleGgx(const Vec2& xi, float roughness);

float ggxDistribution(float nDotH, float roughness);

// V = G / (4 (n . l) (n . v)), so the BRDF is D * V * F.
float smithGgxCorrelatedVisibility(float nDotV, float nDotL, float roughness);

// The LUT texel at (n . v, roughness): specular = F0 * x + F90 * y.
Vec2 integrateSpecularBrdf(float nDotV, float roughness, int sampleCount);
} // namespace BlenderSupport
