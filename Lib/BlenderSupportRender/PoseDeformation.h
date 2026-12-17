#pragma once

#include "Deformation.h"

#include <BlenderSupport/Animation/PoseEvaluation.h>

namespace BlenderSupport::Render
{
// Owns what a ModelDeformation points at for one pose of a model: the
// EvaluatedPose (every node's world matrix, each skinned mesh node's joint
// palette and each mesh node's morph weights). Call update() once a frame
// with the player's pose, or with a pose a PoseEvaluator worked out, and hand
// deformation() to Renderer::render; its spans stay valid until the next
// update() or until this object goes away.
class PoseDeformation
{
public:
    PoseDeformation() = default;
    PoseDeformation(const Model& model, const Pose& pose);

    void update(const Model& model, const Pose& pose);
    void update(EvaluatedPose evaluatedPose);
    void clear();

    ModelDeformation deformation() const;
    Span<const Mat4> nodeWorlds() const;
    const EvaluatedPose& getEvaluatedPose() const;

private:
    EvaluatedPose evaluated;
};
} // namespace BlenderSupport::Render
