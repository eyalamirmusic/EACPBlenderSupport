#pragma once

#include <algorithm>
#include <cmath>

namespace BlenderSupport
{
constexpr auto minimumExposure = 1.f / 256.f;
constexpr auto maximumExposure = 256.f;

// The exposure `stops` photographic stops brighter (negative: darker), kept
// within minimumExposure and maximumExposure.
inline float stepExposure(float exposure, float stops)
{
    return std::clamp(exposure * std::exp2(stops), minimumExposure, maximumExposure);
}
} // namespace BlenderSupport
