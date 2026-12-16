#pragma once

#include <eacp/Core/Maths/Mat4.h>
#include <eacp/Core/Utils/Containers.h>

#include <string>

namespace BlenderSupport
{
struct Skin
{
    std::string name;
    eacp::Vector<int> joints;
    eacp::Vector<eacp::Maths::Mat4> inverseBindMatrices;
    int skeletonRoot = -1;
};
} // namespace BlenderSupport
