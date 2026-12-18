#include "SpecularAntialiasing.h"

#include <algorithm>
#include <cmath>

namespace BlenderSupport
{
float specularKernelRoughness(const Vec3& normalDerivativeX,
                              const Vec3& normalDerivativeY,
                              const SpecularAntialiasing& settings)
{
    auto variance = settings.variance
                    * (dot(normalDerivativeX, normalDerivativeX)
                       + dot(normalDerivativeY, normalDerivativeY));
    return std::clamp(2.f * variance, 0.f, std::max(settings.threshold, 0.f));
}

float antialiasedRoughness(float perceptualRoughness,
                           const Vec3& normalDerivativeX,
                           const Vec3& normalDerivativeY,
                           const SpecularAntialiasing& settings)
{
    auto alpha = perceptualRoughness * perceptualRoughness;
    auto kernel =
        specularKernelRoughness(normalDerivativeX, normalDerivativeY, settings);
    auto alphaSquared = std::min(alpha * alpha + kernel, 1.f);
    return std::max(std::sqrt(std::sqrt(alphaSquared)), perceptualRoughness);
}
} // namespace BlenderSupport
