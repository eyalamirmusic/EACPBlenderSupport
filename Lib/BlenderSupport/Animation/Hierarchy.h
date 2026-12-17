#pragma once

#include "Pose.h"

#include <functional>

namespace BlenderSupport
{
// Works out the local transform to use for a node in place of its animated
// one, from that and its parent's world matrix as this pose composes it: a
// head turned to look at a point, say, on top of the clip.
using LocalTransformOverride =
    std::function<TRS(const TRS& animatedLocal, const Mat4& parentWorld)>;

struct NodeOverride final
{
    int nodeIndex = -1;
    LocalTransformOverride replaceLocal = [](const TRS& animatedLocal, const Mat4&)
    { return animatedLocal; };
};

Vector<Mat4> worldMatrices(const Model& model, const Pose& pose);
Vector<Mat4> worldMatrices(const Model& model);

// worldMatrices, calling each override as its node is reached, parents first,
// and putting the local transform it returns into pose.locals before the
// node's children are composed. Overrides of out-of-range nodes are ignored;
// a later override of the same node replaces an earlier one.
Vector<Mat4> composeWorldMatrices(const Model& model,
                                  Pose& pose,
                                  Span<const NodeOverride> overrides);
} // namespace BlenderSupport
