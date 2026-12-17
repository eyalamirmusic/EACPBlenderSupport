#include "Markers.h"

#include "CollisionVolumes.h"
#include "SceneTraversal.h"

#include <algorithm>
#include <cstdint>

namespace BlenderSupport
{
namespace
{
Marker makeMarker(const Model& model, int nodeIndex, const Mat4& world)
{
    const auto& node = model.nodes[nodeIndex];
    auto placement = world.decompose();

    auto marker = Marker {};
    marker.name = node.name;
    marker.nodeIndex = nodeIndex;
    marker.world = world;
    marker.position = placement.translation;
    marker.rotation = placement.rotation;
    marker.scale = placement.scale;
    marker.extras = node.extras;
    return marker;
}

Vector<std::uint8_t> findSkeletonNodes(const Model& model)
{
    auto isSkeleton = Vector<std::uint8_t> {};
    isSkeleton.resize(model.nodes.size(), 0);

    auto mark = [&](int nodeIndex)
    {
        if (nodeIndex >= 0 && nodeIndex < isSkeleton.size())
            isSkeleton[nodeIndex] = 1;
    };

    for (const auto& skin: model.skins)
    {
        mark(skin.skeletonRoot);

        for (auto joint: skin.joints)
            mark(joint);
    }

    return isSkeleton;
}

bool hasNothingAttached(const Node& node)
{
    return node.meshIndex < 0 && node.cameraIndex < 0 && node.lightIndex < 0
           && node.skinIndex < 0 && !isCollisionNode(node);
}
} // namespace

std::optional<Marker> findMarker(const Model& model, std::string_view name)
{
    auto found = std::optional<Marker> {};

    visitSceneNodes(model,
                    [&](int nodeIndex, const Mat4& world)
                    {
                        if (!found && model.nodes[nodeIndex].name == name)
                            found = makeMarker(model, nodeIndex, world);
                    });

    return found;
}

Vector<Marker> findMarkers(const Model& model)
{
    auto isSkeleton = findSkeletonNodes(model);
    auto markers = Vector<Marker> {};

    visitSceneNodes(model,
                    [&](int nodeIndex, const Mat4& world)
                    {
                        const auto& node = model.nodes[nodeIndex];

                        if (hasNothingAttached(node) && isSkeleton[nodeIndex] == 0)
                            markers.add(makeMarker(model, nodeIndex, world));
                    });

    std::sort(markers.begin(),
              markers.end(),
              [](const Marker& a, const Marker& b)
              { return a.nodeIndex < b.nodeIndex; });
    return markers;
}

Vector<Marker> findMarkersWithPrefix(const Model& model, std::string_view prefix)
{
    auto markers = Vector<Marker> {};

    for (auto& marker: findMarkers(model))
        if (std::string_view(marker.name).starts_with(prefix))
            markers.add(std::move(marker));

    return markers;
}
} // namespace BlenderSupport
