#pragma once

#include <BlenderSupport/Common.h>

namespace BlenderSupport::Render
{
// What a caller animates on a GpuModel for one frame. Every list is optional:
// an entry that is missing or empty leaves that skin, node or matrix at what
// the file says (the rest pose and the default morph weights), so an empty
// ModelDeformation renders the model exactly as it was imported.
//
// Spans only point at the caller's data, which must outlive the render call.
struct ModelDeformation
{
    // The joint palette of each skinned mesh node, indexed like Model::nodes
    // (the node holding the mesh and the skin, not the joints). Entry j is
    // inverse(world(meshNode)) x world(skin.joints[j]) x inverseBind[j], what
    // jointMatrices(model, skinIndex, worlds, meshNodeIndex) returns: the
    // joint matrix relative to the mesh node, which is then drawn with its
    // own world matrix as usual, so the result is glTF's world-space
    // sum of weight_k x world(joint_k) x inverseBind_k x position.
    Vector<Span<const Mat4>> skinPalettes;

    // Morph target weights per node, indexed like Model::nodes. Only the
    // largest maxActiveMorphTargets weights of a primitive are applied.
    Vector<Span<const float>> morphWeights;

    // World matrices indexed like Model::nodes, for rigidly animated nodes.
    // Empty keeps the rest-pose world matrices; otherwise it must hold one
    // matrix per node.
    Span<const Mat4> nodeWorldMatrices;

    Span<const Mat4> skinPalette(int nodeIndex) const;
    Span<const float> morphWeightsOf(int nodeIndex) const;
    const Mat4* nodeWorldMatrix(int nodeIndex) const;
};

inline constexpr int maxActiveMorphTargets = 8;

struct ActiveMorphTarget
{
    int target = 0;
    float weight = 0.f;
};

// The non-zero weights among a primitive's first targetCount targets, largest
// magnitude first, at most maxActiveMorphTargets of them.
Vector<ActiveMorphTarget> selectActiveMorphTargets(Span<const float> weights,
                                                   int targetCount);
} // namespace BlenderSupport::Render
