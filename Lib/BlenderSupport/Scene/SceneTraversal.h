#pragma once

#include "../Model/Model.h"

#include <cstdint>

namespace BlenderSupport
{
// Where a node's mesh is drawn relative to the node: once at the identity, or
// once per EXT_mesh_gpu_instancing instance.
inline Vector<Mat4> instanceMatrices(const Node& node)
{
    auto matrices = Vector<Mat4> {};

    if (node.instances.empty())
    {
        matrices.add(Mat4 {});
        return matrices;
    }

    matrices.reserve(node.instances.size());

    for (const auto& instance: node.instances)
        matrices.add(
            Mat4::fromTRS(instance.translation, instance.rotation, instance.scale));

    return matrices;
}

inline Vector<int> sceneRoots(const Model& model)
{
    auto scene = model.defaultScene;

    if ((scene < 0 || scene >= model.scenes.size()) && !model.scenes.empty())
        scene = 0;

    if (scene >= 0 && scene < model.scenes.size())
        return model.scenes[scene].roots;

    auto roots = Vector<int> {};

    for (int i = 0; i < model.nodes.size(); ++i)
    {
        if (model.nodes[i].parent == -1)
            roots.add(i);
    }

    return roots;
}

// Calls visit(nodeIndex, worldMatrix) once for every node reachable from the
// default scene (or the first scene, or every parentless node when the file
// has no scenes). Out-of-range and repeated node indices are skipped.
template <typename Visitor>
void visitSceneNodes(const Model& model, Visitor&& visit)
{
    struct Pending
    {
        int nodeIndex = -1;
        Mat4 parentWorld;
    };

    auto stack = Vector<Pending> {};

    for (auto root: sceneRoots(model))
        stack.add(Pending {root, {}});

    auto visited = Vector<std::uint8_t> {};
    visited.resize(model.nodes.size(), 0);

    while (!stack.empty())
    {
        auto current = stack.back();
        stack.pop_back();

        if (current.nodeIndex < 0 || current.nodeIndex >= model.nodes.size()
            || visited[current.nodeIndex] != 0)
        {
            continue;
        }

        visited[current.nodeIndex] = 1;

        const auto& node = model.nodes[current.nodeIndex];
        const auto& local = node.local;
        auto world = current.parentWorld
                     * Mat4::fromTRS(local.translation, local.rotation, local.scale);

        visit(current.nodeIndex, world);

        for (auto child: node.children)
            stack.add(Pending {child, world});
    }
}
} // namespace BlenderSupport
