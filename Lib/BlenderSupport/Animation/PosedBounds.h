#pragma once

#include "Pose.h"

namespace BlenderSupport
{
// The world-space bounds of the default scene's meshes in a pose: morph
// targets applied with the pose's weights, skinned vertices moved by their
// joints, rigid meshes by their node's world matrix.
Bounds posedBounds(const Model& model, const Pose& pose);

// The union of posedBounds over sampleCount evenly spaced times of one
// animation, start and end included: a box the whole clip stays inside.
Bounds animationBounds(const Model& model, int animationIndex, int sampleCount = 24);
} // namespace BlenderSupport
