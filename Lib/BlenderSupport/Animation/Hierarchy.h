#pragma once

#include "Pose.h"

namespace BlenderSupport
{
Vector<Mat4> worldMatrices(const Model& model, const Pose& pose);
Vector<Mat4> worldMatrices(const Model& model);
} // namespace BlenderSupport
