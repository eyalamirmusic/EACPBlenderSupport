#pragma once

#include <BlenderSupport/Common.h>
#include <BlenderSupport/Maths/Bounds.h>
#include <BlenderSupport/Scene/SceneCamera.h>

namespace BlenderSupport::Render
{
// Where an orbit camera looks from once it has framed a model: turned to
// yaw and pitch (radians), then its distance scaled by zoom (below 1 is
// closer).
struct OrbitFraming
{
    float yaw = 0.f;
    float pitch = 0.f;
    float zoom = 1.f;
};

struct OrbitCamera
{
    Vec3 target;
    float yaw = 0.45f;
    float pitch = 0.30f;
    float distance = 3.f;
    float verticalFov = 0.78539816f;
    float nearPlane = 0.01f;
    float farPlane = 1000.f;

    // Aims at the bounds' centre from far enough that its bounding sphere
    // fits the view, keeping the direction; empty bounds reset the target
    // and distance.
    void frame(const Bounds& bounds);
    void frame(const Bounds& bounds, const OrbitFraming& framing);

    void orbit(float deltaX, float deltaY);
    void pan(float deltaX, float deltaY, float viewportHeight);
    void dolly(float factor);

    // Takes over from another camera without a jump: the eye and the way it
    // looks are the camera's, the target `distance` in front of it.
    void lookAlong(const SceneCamera& camera);

    // The same target, direction and distance; the lens may differ.
    bool hasSameViewAs(const OrbitCamera& other) const;

    Vec3 eyePosition() const;
    Mat4 viewMatrix() const;
    Mat4 projectionMatrix(float aspectRatio) const;
    Mat4 viewProjectionMatrix(float aspectRatio) const;

    SceneCamera sceneCamera() const;
};

// A default OrbitCamera framed on the bounds, as a SceneCamera.
SceneCamera framedCamera(const Bounds& bounds, const OrbitFraming& framing = {});
} // namespace BlenderSupport::Render
