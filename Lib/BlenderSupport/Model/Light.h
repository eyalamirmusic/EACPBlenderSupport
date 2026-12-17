#pragma once

#include "../Common.h"

#include <numbers>
#include <optional>
#include <string>
#include <string_view>

namespace BlenderSupport
{
enum class LightType
{
    Directional,
    Point,
    Spot
};

constexpr std::string_view lightTypeName(LightType type)
{
    switch (type)
    {
        case LightType::Directional:
            return "directional";
        case LightType::Point:
            return "point";
        case LightType::Spot:
            return "spot";
    }

    return "light";
}

struct Light
{
    std::string name;
    LightType type = LightType::Point;
    Vec3 colour {1, 1, 1};
    float intensity = 1;
    std::optional<float> range;
    float innerConeAngle = 0;
    float outerConeAngle = std::numbers::pi_v<float> / 4;
};
} // namespace BlenderSupport
