#include "Morph.h"

#include <algorithm>

namespace BlenderSupport
{
int morphTargetCount(const Mesh& mesh)
{
    auto count = 0;

    for (const auto& primitive: mesh.primitives)
        count = std::max(count, primitive.morphTargets.size());

    return count;
}

Vector<float> morphWeights(const Model& model, const Pose& pose, int nodeIndex)
{
    auto weights = Vector<float> {};

    if (nodeIndex < 0 || nodeIndex >= model.nodes.size())
        return weights;

    auto meshIndex = model.nodes[nodeIndex].meshIndex;

    if (meshIndex < 0 || meshIndex >= model.meshes.size())
        return weights;

    if (nodeIndex < pose.weights.size())
        weights = pose.weights[nodeIndex];

    weights.resize(morphTargetCount(model.meshes[meshIndex]), 0.f);
    return weights;
}
} // namespace BlenderSupport
