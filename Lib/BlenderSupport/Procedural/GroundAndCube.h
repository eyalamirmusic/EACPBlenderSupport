#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
// A 4 x 4 m ground at y = 0, centred on the origin and facing up, and unless
// withCube is false a 0.6 m cube floating with its centre at (0, 0.8, 0): one
// light grey rough material, a mesh and a root node each, no scene and no
// lights. The smallest scene that shows a shadow.
Model makeGroundAndCube(bool withCube = true);
} // namespace BlenderSupport
