#pragma once

#include "../Model/Model.h"
#include "Sphere.h"

namespace BlenderSupport
{
struct MaterialGridSettings
{
    int roughnessSteps = 7;
    int metallicSteps = 5;
    Vec4 baseColour {0.95f, 0.64f, 0.54f, 1.f};
    float spacing = 1.f;
    SphereSettings sphere {.radius = 0.42f, .segments = 48, .rings = 24};
};

// Where step `index` of `steps` sits along an axis when the steps are
// `spacing` apart and centred on the origin.
float centredOffset(int index, int steps, float spacing);

// index / (steps - 1): 0 for the first step, 1 for the last.
float gridFactor(int index, int steps);

// Spheres in the z = 0 plane, facing +Z: roughness rises from left to right
// along X, metallic from bottom to top along Y, centred on the origin. One
// material, mesh and node per sphere, the node index being
// metallicIndex * roughnessSteps + roughnessIndex. No lights.
Model makeMaterialGrid(const MaterialGridSettings& settings = {});
} // namespace BlenderSupport
