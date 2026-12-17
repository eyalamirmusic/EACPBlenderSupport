#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
// A double-sided 0.24 x 1.5 m strip standing on the origin in the z = 0
// plane, skinned to a three-joint chain at heights 0, 0.5 and 1, with two
// looping clips that rotate the upper joints about Z: "Bend" (2 s) and
// "Wave" (3 s). A character that needs no file, for animation demos and
// tests.
Model makeSkinnedStrip();
} // namespace BlenderSupport
