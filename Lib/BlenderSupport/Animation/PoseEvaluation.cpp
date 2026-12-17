#include "PoseEvaluation.h"

#include "Morph.h"
#include "PosedBounds.h"
#include "SkinPalette.h"

#include "../Maths/NormalMatrix.h"
#include "../Scene/SceneBuilding.h"
#include "../Scene/SceneTraversal.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace BlenderSupport
{
namespace
{
bool isValidNode(const Model& model, int nodeIndex)
{
    return nodeIndex >= 0 && nodeIndex < model.nodes.size();
}

Vector<std::uint8_t> skinJointMask(const Model& model)
{
    auto mask = Vector<std::uint8_t> {};
    mask.resize(model.nodes.size(), 0);

    for (const auto& skin: model.skins)
    {
        for (auto joint: skin.joints)
        {
            if (isValidNode(model, joint))
                mask[joint] = 1;
        }
    }

    return mask;
}

int nearestJointAncestor(const Model& model,
                         const Vector<std::uint8_t>& isJoint,
                         int nodeIndex)
{
    auto ancestor = model.nodes[nodeIndex].parent;

    for (auto steps = 0; isValidNode(model, ancestor) && steps < model.nodes.size();
         ++steps)
    {
        if (isJoint[ancestor] != 0)
            return ancestor;

        ancestor = model.nodes[ancestor].parent;
    }

    return -1;
}

MeshPart meshPartOf(const Model& model,
                    const Vector<std::uint8_t>& isJoint,
                    int nodeIndex)
{
    const auto& node = model.nodes[nodeIndex];
    auto hasSkin = node.skinIndex >= 0 && node.skinIndex < model.skins.size();
    auto parent = isValidNode(model, node.parent) ? node.parent : -1;

    return MeshPart {nodeIndex,
                     node.meshIndex,
                     hasSkin ? node.skinIndex : -1,
                     parent,
                     nearestJointAncestor(model, isJoint, nodeIndex)};
}

Pose crossfadedClipPose(const Model& model,
                        int fromClip,
                        float fromSeconds,
                        int toClip,
                        float toSeconds,
                        float amount)
{
    return blendPoses(clipPose(model, fromClip, fromSeconds),
                      clipPose(model, toClip, toSeconds),
                      amount);
}
} // namespace

Vector<MeshPart> meshParts(const Model& model)
{
    auto isJoint = skinJointMask(model);
    auto parts = Vector<MeshPart> {};

    auto addPart = [&](int nodeIndex, const Mat4&)
    {
        auto meshIndex = model.nodes[nodeIndex].meshIndex;

        if (meshIndex >= 0 && meshIndex < model.meshes.size())
            parts.add(meshPartOf(model, isJoint, nodeIndex));
    };

    visitSceneNodes(model, addPart);
    return parts;
}

Vector<MeshPart> rigidParts(const Model& model)
{
    auto parts = meshParts(model);
    parts.eraseIf([](const MeshPart& part) { return part.isSkinned(); });
    return parts;
}

int findAnimation(const Model& model, std::string_view name)
{
    for (int i = 0; i < model.animations.size(); ++i)
    {
        if (model.animations[i].name == name)
            return i;
    }

    return -1;
}

Pose clipPose(const Model& model, int clipIndex, float seconds)
{
    if (clipIndex < 0 || clipIndex >= model.animations.size())
        return restPose(model);

    return animatedPose(model, model.animations[clipIndex], seconds);
}

int EvaluatedPose::getNodeCount() const
{
    return worldMatrices.size();
}

Mat4 EvaluatedPose::worldMatrixOf(int nodeIndex) const
{
    if (nodeIndex < 0 || nodeIndex >= worldMatrices.size())
        return {};

    return worldMatrices[nodeIndex];
}

Mat4 EvaluatedPose::worldMatrixOf(int nodeIndex, const Mat4& placement) const
{
    return placement * worldMatrixOf(nodeIndex);
}

Mat4 EvaluatedPose::normalMatrixOf(int nodeIndex, const Mat4& placement) const
{
    return normalMatrixFor(worldMatrixOf(nodeIndex, placement));
}

Mat4 EvaluatedPose::matrixRelativeTo(int nodeIndex, int ancestorIndex) const
{
    return worldMatrixOf(ancestorIndex).inverted() * worldMatrixOf(nodeIndex);
}

Span<const Mat4> EvaluatedPose::skinPaletteOf(int nodeIndex) const
{
    if (nodeIndex < 0 || nodeIndex >= skinPalettes.size())
        return {};

    return skinPalettes[nodeIndex];
}

Span<const float> EvaluatedPose::morphWeightsOf(int nodeIndex) const
{
    if (nodeIndex < 0 || nodeIndex >= morphWeights.size())
        return {};

    return morphWeights[nodeIndex];
}

EvaluatedPose evaluatePose(const Model& model,
                           const Pose& pose,
                           Span<const NodeOverride> overrides)
{
    auto resolved = pose;
    auto result = EvaluatedPose {};
    result.worldMatrices = composeWorldMatrices(model, resolved, overrides);

    for (int i = 0; i < model.nodes.size(); ++i)
    {
        const auto& node = model.nodes[i];
        auto hasMesh = node.meshIndex >= 0 && node.meshIndex < model.meshes.size();

        result.skinPalettes.add(
            hasMesh ? jointMatrices(model, node.skinIndex, result.worldMatrices, i)
                    : Vector<Mat4> {});
        result.morphWeights.add(morphWeights(model, resolved, i));
    }

    result.locals = std::move(resolved.locals);
    return result;
}

PoseEvaluator::PoseEvaluator(const Model& modelToPose)
    : model(&modelToPose)
    , parts(meshParts(modelToPose))
{
}

const Model& PoseEvaluator::getModel() const
{
    return *model;
}

const Vector<MeshPart>& PoseEvaluator::getMeshParts() const
{
    return parts;
}

Vector<MeshPart> PoseEvaluator::getRigidParts() const
{
    auto rigid = parts;
    rigid.eraseIf([](const MeshPart& part) { return part.isSkinned(); });
    return rigid;
}

void PoseEvaluator::setOverride(int nodeIndex, LocalTransformOverride replaceLocal)
{
    clearOverride(nodeIndex);
    overrides.add(NodeOverride {nodeIndex, std::move(replaceLocal)});
}

bool PoseEvaluator::setOverride(std::string_view nodeName,
                                LocalTransformOverride replaceLocal)
{
    auto nodeIndex = findNode(*model, nodeName);

    if (nodeIndex < 0)
        return false;

    setOverride(nodeIndex, std::move(replaceLocal));
    return true;
}

void PoseEvaluator::clearOverride(int nodeIndex)
{
    overrides.eraseIf([&](const NodeOverride& entry)
                      { return entry.nodeIndex == nodeIndex; });
}

void PoseEvaluator::clearOverrides()
{
    overrides.clear();
}

bool PoseEvaluator::hasOverride(int nodeIndex) const
{
    return std::any_of(overrides.begin(),
                       overrides.end(),
                       [&](const NodeOverride& entry)
                       { return entry.nodeIndex == nodeIndex; });
}

const EvaluatedPose& PoseEvaluator::evaluate(const Pose& pose)
{
    evaluated = evaluatePose(*model, pose, overrides);
    return evaluated;
}

const EvaluatedPose& PoseEvaluator::evaluate(const AnimationPlayer& player)
{
    return evaluate(player.evaluate(*model));
}

const EvaluatedPose& PoseEvaluator::evaluateRest()
{
    return evaluate(restPose(*model));
}

const EvaluatedPose& PoseEvaluator::evaluateClip(int clipIndex, float seconds)
{
    return evaluate(clipPose(*model, clipIndex, seconds));
}

const EvaluatedPose& PoseEvaluator::evaluateCrossfade(
    int fromClip, float fromSeconds, int toClip, float toSeconds, float amount)
{
    return evaluate(crossfadedClipPose(
        *model, fromClip, fromSeconds, toClip, toSeconds, amount));
}

const EvaluatedPose& PoseEvaluator::getEvaluatedPose() const
{
    return evaluated;
}

Bounds PoseEvaluator::getPosedBounds() const
{
    return posedBounds(*model, evaluated);
}
} // namespace BlenderSupport
