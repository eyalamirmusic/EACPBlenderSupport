#pragma once

#include <eacp/Core/Maths/Vec.h>

#include <numbers>
#include <optional>
#include <string>

namespace BlenderSupport
{
enum class LightType
{
    Directional,
    Point,
    Spot
};

struct Light
{
    std::string name;
    LightType type = LightType::Point;
    eacp::Maths::Vec3 colour {1, 1, 1};
    float intensity = 1;
    std::optional<float> range;
    float innerConeAngle = 0;
    float outerConeAngle = std::numbers::pi_v<float> / 4;
};
} // namespace BlenderSupport
