#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
// A unit cube centred on the origin, each face a different vertex colour on a
// rough dielectric: one material, mesh and node in a default scene. The
// Viewer shows it when no model is open.
Model makeColouredCube();
} // namespace BlenderSupport
