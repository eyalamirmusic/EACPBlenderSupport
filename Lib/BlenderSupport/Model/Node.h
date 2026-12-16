#pragma once

#include <eacp/Core/Maths/Mat4.h>
#include <eacp/Core/Utils/Containers.h>

#include <string>

namespace BlenderSupport
{
struct Node
{
    std::string name;
    int parent = -1;
    eacp::Vector<int> children;
    eacp::Maths::TRS local;
    int meshIndex = -1;
    int skinIndex = -1;
    int cameraIndex = -1;
    int lightIndex = -1;
    eacp::Vector<float> weights;
};

struct Scene
{
    std::string name;
    eacp::Vector<int> roots;
};
} // namespace BlenderSupport
