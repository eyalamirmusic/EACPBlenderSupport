#pragma once

#include "Deformation.h"

#include <BlenderSupport/Animation/Pose.h>

namespace BlenderSupport::Render
{
// Owns what a ModelDeformation points at for one pose of a model: every
// node's world matrix, each skinned mesh node's joint palette and each mesh
// node's morph weights. Call update() once a frame with the player's pose and
// hand deformation() to Renderer::render; its spans stay valid until the next
// update() or until this object goes away.
class PoseDeformation
{
public:
    PoseDeformation() = default;
    PoseDeformation(const Model& model, const Pose& pose);

    void update(const Model& model, const Pose& pose);
    void clear();

    ModelDeformation deformation() const;
    Span<const Mat4> nodeWorlds() const;

private:
    Vector<Mat4> worlds;
    Vector<Vector<Mat4>> palettes;
    Vector<Vector<float>> weights;
};
} // namespace BlenderSupport::Render
