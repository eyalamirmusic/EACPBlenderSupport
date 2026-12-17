#pragma once

#include "AnimationPlayer.h"
#include "Hierarchy.h"

#include <string_view>

namespace BlenderSupport
{
// A mesh node as a game draws it. parentNodeIndex is the node it hangs from
// and boneNodeIndex the nearest ancestor that is a joint of any skin (the
// bone a rigid part rides on, for a mesh parented to a bone in Blender), each
// -1 when there is none.
struct MeshPart final
{
    bool isSkinned() const { return skinIndex >= 0; }

    int nodeIndex = -1;
    int meshIndex = -1;
    int skinIndex = -1;
    int parentNodeIndex = -1;
    int boneNodeIndex = -1;
};

// Every mesh node the default scene reaches, in the order the renderer visits
// them. skinIndex is -1 for a node whose skin index is out of range.
Vector<MeshPart> meshParts(const Model& model);

// The mesh parts without a skin: rigid parts that move with their node, each
// drawn at its node's world matrix times each of instanceMatrices(node).
Vector<MeshPart> rigidParts(const Model& model);

// The first animation with this name, or -1.
int findAnimation(const Model& model, std::string_view name);

// The pose of clipIndex at seconds, or the rest pose for an out-of-range clip.
Pose clipPose(const Model& model, int clipIndex, float seconds);

// A pose resolved into what a renderer or a game's own instance buffers need,
// every list indexed like Model::nodes. World matrices are the model's own
// space, as worldMatrices() gives them; a placement puts the whole model
// somewhere in a game's world.
struct EvaluatedPose final
{
    int getNodeCount() const;

    // The identity for an out-of-range node.
    Mat4 worldMatrixOf(int nodeIndex) const;
    Mat4 worldMatrixOf(int nodeIndex, const Mat4& placement) const;

    // normalMatrixFor(placement x world): what lights the node's normals.
    Mat4 normalMatrixOf(int nodeIndex, const Mat4& placement = {}) const;

    // The node's matrix in the space of one of its ancestors (or any node):
    // inverse(world(ancestor)) x world(node). A body part relative to the
    // character's root, say. The world matrix for an out-of-range ancestor.
    Mat4 matrixRelativeTo(int nodeIndex, int ancestorIndex) const;

    // A skinned mesh node's joint palette, relative to the mesh node (see
    // jointMatrices), so a vertex lands at world(meshNode) x
    // sum(weight_k x palette[joint_k]) x position. Empty for other nodes.
    Span<const Mat4> skinPaletteOf(int nodeIndex) const;

    // A mesh node's morph weights, one per target of its mesh; empty for
    // other nodes.
    Span<const float> morphWeightsOf(int nodeIndex) const;

    // The local transforms the world matrices were composed from, overrides
    // applied.
    Vector<TRS> locals;
    Vector<Mat4> worldMatrices;
    Vector<Vector<Mat4>> skinPalettes;
    Vector<Vector<float>> morphWeights;
};

EvaluatedPose evaluatePose(const Model& model,
                           const Pose& pose,
                           Span<const NodeOverride> overrides = {});

// Poses one model for a game: the clip, crossfade or pose it is given, with
// the node overrides set on it applied as the world matrices are composed.
// Holds on to the model, which must outlive it and keep its nodes.
class PoseEvaluator
{
public:
    explicit PoseEvaluator(const Model& modelToPose);

    const Model& getModel() const;
    const Vector<MeshPart>& getMeshParts() const;
    Vector<MeshPart> getRigidParts() const;

    // Replaces the node's local transform as each pose is evaluated; see
    // LocalTransformOverride. The name form returns false, setting nothing,
    // when no node has that name.
    void setOverride(int nodeIndex, LocalTransformOverride replaceLocal);
    bool setOverride(std::string_view nodeName, LocalTransformOverride replaceLocal);
    void clearOverride(int nodeIndex);
    void clearOverrides();
    bool hasOverride(int nodeIndex) const;

    const EvaluatedPose& evaluate(const Pose& pose);
    const EvaluatedPose& evaluate(const AnimationPlayer& player);
    const EvaluatedPose& evaluateRest();
    const EvaluatedPose& evaluateClip(int clipIndex, float seconds);
    const EvaluatedPose& evaluateCrossfade(
        int fromClip, float fromSeconds, int toClip, float toSeconds, float amount);

    // The last pose evaluated (empty before the first).
    const EvaluatedPose& getEvaluatedPose() const;

    // The world bounds of the last pose evaluated; see posedBounds.
    Bounds getPosedBounds() const;

private:
    const Model* model = nullptr;
    Vector<MeshPart> parts;
    Vector<NodeOverride> overrides;
    EvaluatedPose evaluated;
};
} // namespace BlenderSupport
