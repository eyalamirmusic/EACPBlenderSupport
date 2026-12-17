#include "ModelImageView.h"

#include <utility>

namespace BlenderSupport::Render
{
ModelImageView::ModelImageView(GpuModel modelToDraw,
                               const SceneCamera& cameraToUse,
                               const RenderOptions& optionsToUse)
    : gpuModel(std::move(modelToDraw))
    , camera(cameraToUse)
    , options(optionsToUse)
{
    setSampleCount(1);
}

void ModelImageView::render(GPU::Frame& frame)
{
    renderer.render(frame, gpuModel, camera, options);
}

Graphics::Image ModelImageView::renderImage(int width, int height)
{
    setBounds({0.f, 0.f, static_cast<float>(width), static_cast<float>(height)});
    return renderToImage(1.f);
}

Graphics::Image renderModelImage(const Model& model,
                                 const SceneCamera& camera,
                                 const RenderOptions& options,
                                 int width,
                                 int height)
{
    if (!GPU::Device::shared().isValid())
        return {};

    auto view = ModelImageView {GpuModel::upload(model), camera, options};
    return view.renderImage(width, height);
}
} // namespace BlenderSupport::Render
