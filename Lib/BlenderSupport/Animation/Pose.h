#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
struct Pose
{
    Vector<TRS> locals;
    Vector<Vector<float>> weights;
};

Pose restPose(const Model& model);

void applyAnimation(Pose& pose, const Animation& animation, float time);

Pose animatedPose(const Model& model, const Animation& animation, float time);

Pose blendPoses(const Pose& from, const Pose& to, float amount);

Pose crossfadedPose(const Model& model,
                    const Animation& from,
                    float fromTime,
                    const Animation& to,
                    float toTime,
                    float amount);
} // namespace BlenderSupport
