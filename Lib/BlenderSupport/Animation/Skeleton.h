#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
struct BoneSegment
{
    Vec3 head;
    Vec3 tail;
};

// The world positions of every joint of every skin, each joint once.
Vector<Vec3> jointPositions(const Model& model, Span<const Mat4> worldMatrices);

// One segment from each joint's parent to the joint, for every joint whose
// parent node is a joint of the same skin: the skeleton as lines.
Vector<BoneSegment> boneSegments(const Model& model, Span<const Mat4> worldMatrices);
} // namespace BlenderSupport
