#pragma once

#include "Pose.h"

namespace EACPModels
{
int morphTargetCount(const Mesh& mesh);

Vector<float> morphWeights(const Model& model, const Pose& pose, int nodeIndex);
} // namespace EACPModels
