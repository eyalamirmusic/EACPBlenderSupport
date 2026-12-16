#pragma once

#include <BlenderSupport/BlenderSupport.h>

// The same scene with every EXT_mesh_gpu_instancing instance turned into a
// child node of its own at the instance's TRS, which draws as one plain draw
// per instance: the reference the instanced draws are compared against.
inline BlenderSupport::Model expandInstances(BlenderSupport::Model model)
{
    using BlenderSupport::Node;

    auto originalCount = model.nodes.size();

    for (int i = 0; i < originalCount; ++i)
    {
        if (model.nodes[i].instances.empty())
            continue;

        auto instances = model.nodes[i].instances;
        auto meshIndex = model.nodes[i].meshIndex;
        model.nodes[i].instances.clear();
        model.nodes[i].meshIndex = -1;

        for (const auto& instance: instances)
        {
            auto child = Node {};
            child.parent = i;
            child.local = instance;
            child.meshIndex = meshIndex;
            child.weights = model.nodes[i].weights;
            model.nodes[i].children.add(static_cast<int>(model.nodes.size()));
            model.nodes.add(std::move(child));
        }
    }

    return model;
}
