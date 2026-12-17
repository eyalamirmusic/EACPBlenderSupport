#include "AnimatedModel.h"

#include <BlenderSupport/Animation/PosedBounds.h>

#include <utility>

namespace BlenderSupport::Render
{
AnimatedModel::AnimatedModel(Model modelToShow)
{
    setModel(std::move(modelToShow));
}

void AnimatedModel::setModel(Model modelToShow)
{
    model = std::move(modelToShow);
    gpuModel = GpuModel::upload(model);
    player = AnimationPlayer {model};
    refreshPose();
}

const Model& AnimatedModel::getModel() const
{
    return model;
}

GpuModel& AnimatedModel::getGpuModel()
{
    return gpuModel;
}

const GpuModel& AnimatedModel::getGpuModel() const
{
    return gpuModel;
}

AnimationPlayer& AnimatedModel::getPlayer()
{
    return player;
}

const AnimationPlayer& AnimatedModel::getPlayer() const
{
    return player;
}

bool AnimatedModel::hasAnimations() const
{
    return !model.animations.empty();
}

int AnimatedModel::clipCount() const
{
    return model.animations.size();
}

Pose AnimatedModel::currentPose() const
{
    return hasAnimations() ? player.evaluate(model) : restPose(model);
}

void AnimatedModel::refreshPose()
{
    pose.update(model, currentPose());
}

void AnimatedModel::showPose(const Pose& poseToShow)
{
    pose.update(model, poseToShow);
}

void AnimatedModel::showPose(EvaluatedPose evaluatedPose)
{
    pose.update(std::move(evaluatedPose));
}

const EvaluatedPose& AnimatedModel::getEvaluatedPose() const
{
    return pose.getEvaluatedPose();
}

void AnimatedModel::update(float deltaSeconds)
{
    if (!hasAnimations())
        return;

    player.update(deltaSeconds);
    refreshPose();
}

ModelDeformation AnimatedModel::deformation() const
{
    return pose.deformation();
}

Span<const Mat4> AnimatedModel::nodeWorlds() const
{
    return pose.nodeWorlds();
}

Bounds AnimatedModel::currentBounds() const
{
    return posedBounds(model, pose.getEvaluatedPose());
}

Bounds AnimatedModel::framingBounds() const
{
    auto clip = player.getClip();
    auto bounds = clip >= 0 ? animationBounds(model, clip) : gpuModel.bounds;
    return bounds.empty() ? gpuModel.bounds : bounds;
}
} // namespace BlenderSupport::Render
