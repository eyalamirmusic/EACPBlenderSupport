#include "Hierarchy.h"

#include <cstdint>

namespace BlenderSupport
{
namespace
{
Mat4 localMatrix(const Model& model, const Pose& pose, int nodeIndex)
{
    const auto& local = nodeIndex < pose.locals.size()
                            ? pose.locals[nodeIndex]
                            : model.nodes[nodeIndex].local;

    return Mat4::fromTRS(local.translation, local.rotation, local.scale);
}

bool isRoot(const Model& model, int nodeIndex)
{
    auto parent = model.nodes[nodeIndex].parent;
    return parent < 0 || parent >= model.nodes.size();
}
} // namespace

Vector<Mat4> worldMatrices(const Model& model, const Pose& pose)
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
        worlds[index] = current.parentWorld * localMatrix(model, pose, index);

        for (auto child: model.nodes[index].children)
            stack.add(Pending {child, worlds[index]});
    }

    for (int i = 0; i < count; ++i)
    {
        if (visited[i] == 0)
            worlds[i] = localMatrix(model, pose, i);
    }

    return worlds;
}

Vector<Mat4> worldMatrices(const Model& model)
{
    return worldMatrices(model, restPose(model));
}
} // namespace BlenderSupport
