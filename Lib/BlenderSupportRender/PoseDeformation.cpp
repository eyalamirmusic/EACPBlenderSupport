#include "PoseDeformation.h"

#include <utility>

namespace BlenderSupport::Render
{
PoseDeformation::PoseDeformation(const Model& model, const Pose& pose)
{
    update(model, pose);
}

void PoseDeformation::update(const Model& model, const Pose& pose)
{
    evaluated = evaluatePose(model, pose);
}

void PoseDeformation::update(EvaluatedPose evaluatedPose)
{
    evaluated = std::move(evaluatedPose);
}

void PoseDeformation::clear()
{
    evaluated = {};
}

ModelDeformation PoseDeformation::deformation() const
{
    auto result = ModelDeformation {};
    result.nodeWorldMatrices = evaluated.worldMatrices;

    for (const auto& palette: evaluated.skinPalettes)
        result.skinPalettes.add(Span<const Mat4> {palette});

    for (const auto& nodeWeights: evaluated.morphWeights)
        result.morphWeights.add(Span<const float> {nodeWeights});

    return result;
}

Span<const Mat4> PoseDeformation::nodeWorlds() const
{
    return evaluated.worldMatrices;
}

const EvaluatedPose& PoseDeformation::getEvaluatedPose() const
{
    return evaluated;
}
} // namespace BlenderSupport::Render
