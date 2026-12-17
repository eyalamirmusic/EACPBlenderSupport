#pragma once

#include "Pose.h"

namespace BlenderSupport
{
struct EvaluatedPose;

// The world-space bounds of the default scene's meshes in a pose: morph
// targets applied with the pose's weights, skinned vertices moved by their
// joints, rigid meshes by their node's world matrix.
Bounds posedBounds(const Model& model, const Pose& pose);

// The same for a pose already evaluated, node overrides included. Empty when
// the pose was evaluated for a model with a different node count.
Bounds posedBounds(const Model& model, const EvaluatedPose& evaluated);

// The union of posedBounds over sampleCount evenly spaced times of one
// animation, start and end included: a box the whole clip stays inside.
Bounds animationBounds(const Model& model, int animationIndex, int sampleCount = 24);
} // namespace BlenderSupport
