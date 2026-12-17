#include "FlyThroughCamera.h"

namespace BlenderSupport::Render
{
void FlyThroughCamera::reset(const Model& model, const Bounds& bounds)
{
    cameraNode = firstCameraNode(model);
    following = hasSceneCamera();
    orbit.frame(bounds);
}

bool FlyThroughCamera::hasSceneCamera() const
{
    return cameraNode >= 0;
}

int FlyThroughCamera::sceneCameraNode() const
{
    return cameraNode;
}

bool FlyThroughCamera::isFollowing() const
{
    return following && hasSceneCamera();
}

void FlyThroughCamera::follow()
{
    following = hasSceneCamera();
}

void FlyThroughCamera::stopFollowing()
{
    following = false;
}

void FlyThroughCamera::takeOver(const Model& model, Span<const Mat4> worlds)
{
    if (!isFollowing())
        return;

    orbit.lookAlong(current(model, worlds));
    following = false;
}

void FlyThroughCamera::toggle(const Model& model, Span<const Mat4> worlds)
{
    if (isFollowing())
        takeOver(model, worlds);
    else
        follow();
}

SceneCamera FlyThroughCamera::current(const Model& model,
                                      Span<const Mat4> worlds) const
{
    if (!isFollowing())
        return orbit.sceneCamera();

    return cameraAtNode(model, cameraNode, worlds).value_or(orbit.sceneCamera());
}
} // namespace BlenderSupport::Render
