#pragma once

#include <BlenderSupport/Common.h>
#include <BlenderSupport/Maths/Bounds.h>
#include <BlenderSupport/Scene/SceneCamera.h>

namespace BlenderSupport::Render
{
struct OrbitCamera
{
    Vec3 target;
    float yaw = 0.45f;
    float pitch = 0.30f;
    float distance = 3.f;
    float verticalFov = 0.78539816f;
    float nearPlane = 0.01f;
    float farPlane = 1000.f;

    void frame(const Bounds& bounds);
    void orbit(float deltaX, float deltaY);
    void pan(float deltaX, float deltaY, float viewportHeight);
    void dolly(float factor);

    Vec3 eyePosition() const;
    Mat4 viewMatrix() const;
    Mat4 projectionMatrix(float aspectRatio) const;
    Mat4 viewProjectionMatrix(float aspectRatio) const;

    SceneCamera sceneCamera() const;
};
} // namespace BlenderSupport::Render
