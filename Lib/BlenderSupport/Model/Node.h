#pragma once

#include "../Common.h"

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
};

struct Scene
{
    std::string name;
    Vector<int> roots;
};
} // namespace BlenderSupport
