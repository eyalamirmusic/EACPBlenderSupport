#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
Vector<Mat4> jointMatrices(const Model& model,
                           int skinIndex,
                           Span<const Mat4> worldMatrices,
                           int meshNodeIndex = -1);
} // namespace BlenderSupport
