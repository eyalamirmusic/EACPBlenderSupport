#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
// A perspective camera as the renderer draws with it: a view matrix, the eye it
// was built from and the lens. Right-handed, looking down the view's -Z, with
// eacp's [0, 1] depth range.
struct SceneCamera
{
    Mat4 view;
    Vec3 eye;
    float verticalFov = 0.78539816f;
    float nearPlane = 0.01f;
    float farPlane = 1000.f;

    // The way the camera looks, in world space.
    Vec3 forward() const;

    Mat4 projection(float aspectRatio) const;
    Mat4 viewProjection(float aspectRatio) const;
};

// A glTF camera placed by its node's world matrix. Scale on the node is
// dropped, as glTF asks; an orthographic camera becomes a perspective one with
// the default lens, and a perspective one without a far plane gets 1000.
SceneCamera cameraFromNode(const Camera& camera, const Mat4& nodeWorld);

// The nodes of the default scene that carry a camera, in node order.
Vector<int> cameraNodes(const Model& model);
} // namespace BlenderSupport
