#pragma once

#include "../Common.h"

#include <string>

namespace BlenderSupport
{
struct Skin
{
    std::string name;
    Vector<int> joints;
    Vector<Mat4> inverseBindMatrices;
    int skeletonRoot = -1;
};
} // namespace BlenderSupport
