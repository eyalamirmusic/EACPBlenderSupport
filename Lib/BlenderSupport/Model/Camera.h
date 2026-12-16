#pragma once

#include <optional>
#include <string>
#include <variant>

namespace BlenderSupport
{
struct Perspective
{
    float verticalFov = 0;
    std::optional<float> aspectRatio;
    float nearPlane = 0;
    std::optional<float> farPlane;
};

struct Orthographic
{
    float xMag = 0;
    float yMag = 0;
    float nearPlane = 0;
    float farPlane = 0;
};

struct Camera
{
    std::string name;
    std::variant<Perspective, Orthographic> projection;
};
} // namespace BlenderSupport
