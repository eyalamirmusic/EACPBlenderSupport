#pragma once

#include "Extras.h"

#include <string>

namespace BlenderSupport
{
struct Node
{
    std::string name;
    int parent = -1;
    Vector<int> children;
    TRS local;
    int meshIndex = -1;
    int skinIndex = -1;
    int cameraIndex = -1;
    int lightIndex = -1;
    Vector<float> weights;

    // EXT_mesh_gpu_instancing: the mesh is drawn once per entry, each placed
    // by node world x instance TRS. Empty for an ordinary node.
    Vector<TRS> instances;

    Extras extras;
};

struct Scene
{
    std::string name;
    Vector<int> roots;
    Extras extras;
};
} // namespace BlenderSupport
