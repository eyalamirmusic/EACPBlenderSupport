#include "SceneCamera.h"

#include "SceneTraversal.h"

#include <algorithm>
#include <variant>

namespace BlenderSupport
{
namespace
{
constexpr auto defaultFarPlane = 1000.f;

SceneCamera perspectiveCamera(const Perspective& lens)
{
    auto camera = SceneCamera {};

    if (lens.verticalFov > 0.f)
        camera.verticalFov = lens.verticalFov;

    if (lens.nearPlane > 0.f)
        camera.nearPlane = lens.nearPlane;

    camera.farPlane =
        std::max(lens.farPlane.value_or(defaultFarPlane), camera.nearPlane * 2.f);
    return camera;
}
} // namespace

Vec3 SceneCamera::forward() const
{
    return normalize(Vec3 {-view.at(0, 2), -view.at(1, 2), -view.at(2, 2)});
}

Mat4 SceneCamera::projection(float aspectRatio) const
{
    auto safeAspect = aspectRatio > 1e-4f ? aspectRatio : 1.f;
    return Mat4::perspective(safeAspect, verticalFov, nearPlane, farPlane);
}

Mat4 SceneCamera::viewProjection(float aspectRatio) const
{
    return projection(aspectRatio) * view;
}

SceneCamera cameraFromNode(const Camera& camera, const Mat4& nodeWorld)
{
    const auto* lens = std::get_if<Perspective>(&camera.projection);
    auto result = lens != nullptr ? perspectiveCamera(*lens) : SceneCamera {};

    auto placement = nodeWorld.decompose();
    auto unscaled =
        Mat4::fromTRS(placement.translation, placement.rotation, {1.f, 1.f, 1.f});
    result.view = unscaled.inverted();
    result.eye = placement.translation;
    return result;
}

Vector<int> cameraNodes(const Model& model)
{
    auto nodes = Vector<int> {};

    visitSceneNodes(model,
                    [&](int nodeIndex, const Mat4&)
                    {
                        auto camera = model.nodes[nodeIndex].cameraIndex;

                        if (camera >= 0 && camera < model.cameras.size())
                            nodes.add(nodeIndex);
                    });

    std::sort(nodes.begin(), nodes.end());
    return nodes;
}

int firstCameraNode(const Model& model)
{
    auto nodes = cameraNodes(model);
    return nodes.empty() ? -1 : nodes.front();
}

std::optional<SceneCamera>
    cameraAtNode(const Model& model, int nodeIndex, Span<const Mat4> worlds)
{
    if (nodeIndex < 0 || nodeIndex >= model.nodes.size()
        || nodeIndex >= static_cast<int>(worlds.size()))
        return std::nullopt;

    auto cameraIndex = model.nodes[nodeIndex].cameraIndex;

    if (cameraIndex < 0 || cameraIndex >= model.cameras.size())
        return std::nullopt;

    return cameraFromNode(model.cameras[cameraIndex], worlds[nodeIndex]);
}
} // namespace BlenderSupport
