#include "PoseDeformation.h"

#include <BlenderSupport/Animation/Hierarchy.h>
#include <BlenderSupport/Animation/Morph.h>
#include <BlenderSupport/Animation/SkinPalette.h>

namespace BlenderSupport::Render
{
PoseDeformation::PoseDeformation(const Model& model, const Pose& pose)
{
    update(model, pose);
}

void PoseDeformation::update(const Model& model, const Pose& pose)
{
    worlds = worldMatrices(model, pose);
    palettes.clear();
    weights.clear();

    for (int i = 0; i < model.nodes.size(); ++i)
    {
        const auto& node = model.nodes[i];
        auto hasMesh = node.meshIndex >= 0 && node.meshIndex < model.meshes.size();

        palettes.add(hasMesh ? jointMatrices(model, node.skinIndex, worlds, i)
                             : Vector<Mat4> {});
        weights.add(morphWeights(model, pose, i));
    }
}

void PoseDeformation::clear()
{
    worlds.clear();
    palettes.clear();
    weights.clear();
}

ModelDeformation PoseDeformation::deformation() const
{
    auto result = ModelDeformation {};
    result.nodeWorldMatrices = worlds;

    for (const auto& palette: palettes)
        result.skinPalettes.add(Span<const Mat4> {palette});

    for (const auto& nodeWeights: weights)
        result.morphWeights.add(Span<const float> {nodeWeights});

    return result;
}

Span<const Mat4> PoseDeformation::nodeWorlds() const
{
    return worlds;
}
} // namespace BlenderSupport::Render
