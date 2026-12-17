#include "PosedBounds.h"

#include "Hierarchy.h"
#include "Morph.h"
#include "PoseEvaluation.h"
#include "Sampler.h"
#include "SkinPalette.h"

#include "../Scene/SceneTraversal.h"

#include <algorithm>

namespace BlenderSupport
{
namespace
{
Vec3 morphedPosition(const Primitive& primitive,
                     Span<const float> weights,
                     int vertexIndex)
{
    auto position = primitive.vertices[vertexIndex].position;
    auto count = std::min(weights.size(), primitive.morphTargets.size());

    for (int t = 0; t < count; ++t)
    {
        const auto& deltas = primitive.morphTargets[t].positions;

        if (weights[t] != 0.f && vertexIndex < deltas.size())
            position = position + deltas[vertexIndex] * weights[t];
    }

    return position;
}

Vec3 skinnedPosition(const Vertex& vertex,
                     const Vec3& position,
                     Span<const Mat4> palette,
                     const Mat4& meshWorld)
{
    auto weights = Array<float, 4> {
        vertex.weights.x, vertex.weights.y, vertex.weights.z, vertex.weights.w};
    auto result = Vec3 {};
    auto total = 0.f;

    for (int k = 0; k < 4; ++k)
    {
        auto joint = static_cast<int>(vertex.joints[k]);

        if (weights[k] == 0.f || joint >= palette.size())
            continue;

        result = result + transformPoint(palette[joint], position) * weights[k];
        total += weights[k];
    }

    if (total <= 0.f)
        return transformPoint(meshWorld, position);

    return result * (1.f / total);
}

void includeMesh(Bounds& bounds,
                 const Mesh& mesh,
                 Span<const float> weights,
                 Span<const Mat4> palette,
                 const Mat4& meshWorld)
{
    auto skinned = !palette.empty();

    for (const auto& primitive: mesh.primitives)
    {
        for (int v = 0; v < primitive.vertices.size(); ++v)
        {
            auto position = morphedPosition(primitive, weights, v);

            if (skinned)
                bounds.include(skinnedPosition(
                    primitive.vertices[v], position, palette, meshWorld));
            else
                bounds.include(transformPoint(meshWorld, position));
        }
    }
}

template <typename WeightsOfNode>
Bounds boundsOfScene(const Model& model,
                     Span<const Mat4> worlds,
                     WeightsOfNode&& weightsOfNode)
{
    auto bounds = Bounds {};

    auto includeNode = [&](int nodeIndex, const Mat4&)
    {
        const auto& node = model.nodes[nodeIndex];

        if (node.meshIndex < 0 || node.meshIndex >= model.meshes.size())
            return;

        auto weights = weightsOfNode(nodeIndex);
        auto palette = jointMatrices(model, node.skinIndex, worlds);
        for (const auto& instance: instanceMatrices(node))
            includeMesh(bounds,
                        model.meshes[node.meshIndex],
                        weights,
                        palette,
                        worlds[nodeIndex] * instance);
    };

    visitSceneNodes(model, includeNode);
    return bounds;
}
} // namespace

Bounds posedBounds(const Model& model, const Pose& pose)
{
    auto worlds = worldMatrices(model, pose);
    return boundsOfScene(model,
                         worlds,
                         [&](int nodeIndex)
                         { return morphWeights(model, pose, nodeIndex); });
}

Bounds posedBounds(const Model& model, const EvaluatedPose& evaluated)
{
    if (evaluated.getNodeCount() != model.nodes.size())
        return {};

    return boundsOfScene(model,
                         evaluated.worldMatrices,
                         [&](int nodeIndex)
                         { return evaluated.morphWeightsOf(nodeIndex); });
}

Bounds animationBounds(const Model& model, int animationIndex, int sampleCount)
{
    if (animationIndex < 0 || animationIndex >= model.animations.size())
        return posedBounds(model, restPose(model));

    const auto& animation = model.animations[animationIndex];
    auto duration = animationDuration(animation);
    auto steps = std::max(sampleCount, 2) - 1;
    auto bounds = Bounds {};

    for (int i = 0; i <= steps; ++i)
    {
        auto time = duration * static_cast<float>(i) / static_cast<float>(steps);
        bounds.include(posedBounds(model, animatedPose(model, animation, time)));
    }

    return bounds;
}
} // namespace BlenderSupport
