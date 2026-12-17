#include "Hierarchy.h"

#include <cstdint>

namespace BlenderSupport
{
namespace
{
const TRS& localOf(const Model& model, const Pose& pose, int nodeIndex)
{
    return nodeIndex < pose.locals.size() ? pose.locals[nodeIndex]
                                          : model.nodes[nodeIndex].local;
}

Mat4 matrixOf(const TRS& local)
{
    return Mat4::fromTRS(local.translation, local.rotation, local.scale);
}

bool isRoot(const Model& model, int nodeIndex)
{
    auto parent = model.nodes[nodeIndex].parent;
    return parent < 0 || parent >= model.nodes.size();
}

// Multiplies localMatrix(nodeIndex, parentWorld) onto each node's parent's
// world matrix, parents first. Nodes no root reaches (a cycle) get their
// local matrix alone.
template <typename LocalMatrix>
Vector<Mat4> composeFromRoots(const Model& model, LocalMatrix&& localMatrix)
{
    struct Pending
    {
        int nodeIndex = -1;
        Mat4 parentWorld;
    };

    auto count = model.nodes.size();
    auto worlds = Vector<Mat4> {};
    worlds.resize(count);

    auto visited = Vector<std::uint8_t> {};
    visited.resize(count, 0);

    auto stack = Vector<Pending> {};

    for (int i = 0; i < count; ++i)
    {
        if (isRoot(model, i))
            stack.add(Pending {i, {}});
    }

    while (!stack.empty())
    {
        auto current = stack.back();
        stack.pop_back();

        auto index = current.nodeIndex;

        if (index < 0 || index >= count || visited[index] != 0)
            continue;

        visited[index] = 1;
        worlds[index] =
            current.parentWorld * localMatrix(index, current.parentWorld);

        for (auto child: model.nodes[index].children)
            stack.add(Pending {child, worlds[index]});
    }

    for (int i = 0; i < count; ++i)
    {
        if (visited[i] == 0)
            worlds[i] = localMatrix(i, Mat4 {});
    }

    return worlds;
}

Vector<const LocalTransformOverride*>
    overridesByNode(const Model& model, Span<const NodeOverride> overrides)
{
    auto byNode = Vector<const LocalTransformOverride*> {};
    byNode.resize(model.nodes.size(), nullptr);

    for (const auto& entry: overrides)
    {
        if (entry.nodeIndex >= 0 && entry.nodeIndex < byNode.size())
            byNode[entry.nodeIndex] = &entry.replaceLocal;
    }

    return byNode;
}
} // namespace

Vector<Mat4> worldMatrices(const Model& model, const Pose& pose)
{
    return composeFromRoots(model,
                            [&](int nodeIndex, const Mat4&)
                            { return matrixOf(localOf(model, pose, nodeIndex)); });
}

Vector<Mat4> worldMatrices(const Model& model)
{
    return worldMatrices(model, restPose(model));
}

Vector<Mat4> composeWorldMatrices(const Model& model,
                                  Pose& pose,
                                  Span<const NodeOverride> overrides)
{
    for (auto i = pose.locals.size(); i < model.nodes.size(); ++i)
        pose.locals.add(model.nodes[i].local);

    auto byNode = overridesByNode(model, overrides);

    auto localMatrix = [&](int nodeIndex, const Mat4& parentWorld)
    {
        auto& local = pose.locals[nodeIndex];

        if (const auto* replaceLocal = byNode[nodeIndex])
            local = (*replaceLocal)(local, parentWorld);

        return matrixOf(local);
    };

    return composeFromRoots(model, localMatrix);
}
} // namespace BlenderSupport
