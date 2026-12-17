#pragma once

#include "Renderer.h"

namespace BlenderSupport::Render
{
// A view that draws one model through a fixed camera, single-sampled at the
// drawable: what a headless render needs (thumbnails, self-checks, golden
// images) through GPUView::renderToImage, or a still embedded in a UI.
class ModelImageView : public GPU::GPUView
{
public:
    ModelImageView(GpuModel modelToDraw,
                   const SceneCamera& cameraToUse,
                   const RenderOptions& optionsToUse = {});

    void render(GPU::Frame& frame) override;

    // Sizes the view to width x height points and renders it at scale 1.
    Graphics::Image renderImage(int width, int height);

    GpuModel gpuModel;
    SceneCamera camera;
    RenderOptions options;
    Renderer renderer;
};

// Uploads the model and renders one width x height frame of it, with the
// neutral environment. Invalid when there is no GPU device.
Graphics::Image renderModelImage(const Model& model,
                                 const SceneCamera& camera,
                                 const RenderOptions& options,
                                 int width,
                                 int height);
} // namespace BlenderSupport::Render
