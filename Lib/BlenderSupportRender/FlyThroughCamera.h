#pragma once

#include "OrbitCamera.h"

#include <BlenderSupport/Scene/SceneCamera.h>

namespace BlenderSupport::Render
{
// What a view draws a scene with: the scene's own glTF camera, placed by the
// posed node matrices so that it flies as the file's animation moves it, or
// an orbit camera the user drives. Taking over from the scene's camera keeps
// the picture where it was (OrbitCamera::lookAlong).
class FlyThroughCamera
{
public:
    // Follows the scene's first camera when it has one, and frames the orbit
    // camera on the bounds either way.
    void reset(const Model& model, const Bounds& bounds);

    bool hasSceneCamera() const;
    int sceneCameraNode() const;

    // Whether the scene's camera is what current() returns.
    bool isFollowing() const;

    // Follows the scene's camera, when there is one.
    void follow();

    // Orbits from where the camera was framed or last left, with no jump.
    void stopFollowing();

    // Orbits from wherever the scene's camera is now: worlds are this
    // frame's node matrices, as current() takes them.
    void takeOver(const Model& model, Span<const Mat4> worlds);

    // Switches between following and orbiting, taking over without a jump.
    void toggle(const Model& model, Span<const Mat4> worlds);

    // The scene's camera placed by worlds (from worldMatrices, or an
    // AnimatedModel's nodeWorlds) while following, else the orbit camera.
    SceneCamera current(const Model& model, Span<const Mat4> worlds) const;

    OrbitCamera orbit;

private:
    int cameraNode = -1;
    bool following = false;
};
} // namespace BlenderSupport::Render
