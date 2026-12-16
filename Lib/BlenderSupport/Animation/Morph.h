#pragma once

#include "Pose.h"

namespace BlenderSupport
{
int morphTargetCount(const Mesh& mesh);

Vector<float> morphWeights(const Model& model, const Pose& pose, int nodeIndex);
} // namespace BlenderSupport
