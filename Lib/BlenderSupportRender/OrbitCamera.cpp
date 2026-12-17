#include "OrbitCamera.h"

#include <algorithm>
#include <cmath>

namespace BlenderSupport::Render
{
void OrbitCamera::frame(const Bounds& bounds)
{
    if (bounds.empty())
    {
        target = Vec3 {};
        distance = 3.f;
        nearPlane = 0.01f;
        farPlane = 1000.f;
        return;
    }

    target = bounds.centre();
    auto radius = std::max(length(bounds.size()) * 0.5f, 1e-3f);
    auto halfFov = std::max(verticalFov * 0.5f, 0.05f);
    distance = (radius / std::sin(halfFov)) * 1.15f;
    nearPlane = std::max(radius * 0.01f, 1e-4f);
    farPlane = std::max(distance + radius * 100.f, nearPlane + 10.f);
}

void OrbitCamera::frame(const Bounds& bounds, const OrbitFraming& framing)
{
    frame(bounds);
    yaw = framing.yaw;
    pitch = framing.pitch;
    distance *= framing.zoom;
}

void OrbitCamera::lookAlong(const SceneCamera& camera)
{
    auto forward = camera.forward();
    target = camera.eye + forward * distance;
    yaw = std::atan2(-forward.x, -forward.z);
    pitch = std::asin(std::clamp(-forward.y, -1.f, 1.f));
}

bool OrbitCamera::hasSameViewAs(const OrbitCamera& other) const
{
    return target == other.target && yaw == other.yaw && pitch == other.pitch
           && distance == other.distance;
}

void OrbitCamera::orbit(float deltaX, float deltaY)
{
    constexpr auto sensitivity = 0.008f;
    constexpr auto maxPitch = 1.553343f;
    yaw -= deltaX * sensitivity;
    pitch = std::clamp(pitch + deltaY * sensitivity, -maxPitch, maxPitch);
}

void OrbitCamera::pan(float deltaX, float deltaY, float viewportHeight)
{
    auto safeHeight = std::max(viewportHeight, 1.f);
    auto worldHeight = 2.f * distance * std::tan(verticalFov * 0.5f);
    auto unitsPerPixel = worldHeight / safeHeight;

    auto forward = normalize(target - eyePosition());
    auto right = normalize(cross(forward, Vec3 {0.f, 1.f, 0.f}));
    auto up = cross(right, forward);

    target -= right * (deltaX * unitsPerPixel);
    target += up * (deltaY * unitsPerPixel);
}

void OrbitCamera::dolly(float factor)
{
    if (factor <= 0.f)
        return;

    distance = std::clamp(distance * factor, 0.05f, 100000.f);
    nearPlane = std::max(distance * 0.002f, 1e-4f);
    farPlane = std::max(distance * 200.f, nearPlane + 10.f);
}

Vec3 OrbitCamera::eyePosition() const
{
    auto cosPitch = std::cos(pitch);
    auto offset =
        Vec3 {std::sin(yaw) * cosPitch, std::sin(pitch), std::cos(yaw) * cosPitch};
    return target + offset * distance;
}

Mat4 OrbitCamera::viewMatrix() const
{
    return Mat4::lookAt(eyePosition(), target, Vec3 {0.f, 1.f, 0.f});
}

Mat4 OrbitCamera::projectionMatrix(float aspectRatio) const
{
    auto safeAspect = aspectRatio > 1e-4f ? aspectRatio : 1.f;
    return Mat4::perspective(safeAspect, verticalFov, nearPlane, farPlane);
}

Mat4 OrbitCamera::viewProjectionMatrix(float aspectRatio) const
{
    return projectionMatrix(aspectRatio) * viewMatrix();
}

SceneCamera OrbitCamera::sceneCamera() const
{
    return {viewMatrix(), eyePosition(), verticalFov, nearPlane, farPlane};
}

SceneCamera framedCamera(const Bounds& bounds, const OrbitFraming& framing)
{
    auto orbit = OrbitCamera {};
    orbit.frame(bounds, framing);
    return orbit.sceneCamera();
}
} // namespace BlenderSupport::Render
