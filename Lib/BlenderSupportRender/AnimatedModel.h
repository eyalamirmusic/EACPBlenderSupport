#pragma once

#include "GpuModel.h"
#include "PoseDeformation.h"

#include <BlenderSupport/Animation/AnimationPlayer.h>

namespace BlenderSupport::Render
{
// A model ready to draw and animate: the imported Model, its GpuModel, an
// AnimationPlayer for its clips and the PoseDeformation that carries the
// player's pose to the renderer. Call update() once a frame and hand
// deformation() to Renderer::render. A model without clips shows its rest
// pose.
class AnimatedModel
{
public:
    AnimatedModel() = default;
    explicit AnimatedModel(Model modelToShow);

    // Uploads the model and starts over with a new, stopped player on the
    // first clip (if any), showing its pose.
    void setModel(Model modelToShow);

    const Model& getModel() const;
    GpuModel& getGpuModel();
    const GpuModel& getGpuModel() const;
    AnimationPlayer& getPlayer();
    const AnimationPlayer& getPlayer() const;

    bool hasAnimations() const;
    int clipCount() const;

    // The player's pose, or the rest pose without clips.
    Pose currentPose() const;

    // Sets the drawn pose from the player: after play(), setTime() or any
    // other change made through getPlayer().
    void refreshPose();

    // Draws this pose instead, until the next refreshPose() or update().
    void showPose(const Pose& pose);

    // Draws a pose evaluated for this model, overrides and all (see
    // PoseEvaluator), until the next refreshPose() or update().
    void showPose(EvaluatedPose evaluatedPose);

    // What is drawn: the matrices, palettes and weights of the shown pose.
    const EvaluatedPose& getEvaluatedPose() const;

    // Advances the player and refreshes the pose; nothing without clips.
    void update(float deltaSeconds);

    ModelDeformation deformation() const;
    Span<const Mat4> nodeWorlds() const;

    // The world bounds of the shown pose (the player's, or the last given to
    // showPose), skinning, morphs and overrides applied.
    Bounds currentBounds() const;

    // Bounds the whole of the current clip stays inside, or the uploaded
    // model's bounds when no clip plays or the clip's are empty.
    Bounds framingBounds() const;

private:
    Model model;
    GpuModel gpuModel;
    AnimationPlayer player {Model {}};
    PoseDeformation pose;
};
} // namespace BlenderSupport::Render
