#pragma once

#include "../Model/Mesh.h"

namespace BlenderSupport
{
struct SphereSettings
{
    float radius = 1.f;
    int segments = 48;
    int rings = 24;
    int materialIndex = -1;
};

// A UV sphere centred on the origin, Y up, CCW front faces outward. u runs
// around the equator from +Z towards +X, v from the north pole down, and the
// tangent follows u with a bitangent sign of +1.
Primitive makeUvSphere(const SphereSettings& settings = {});
} // namespace BlenderSupport
