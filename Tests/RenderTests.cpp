#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Maths/Maths.h>
#include <eacp/GPU/GPU.h>
#include <eacp/TestSupport/Pixels.h>

#include <cmath>
#include <optional>
#include <string_view>

using namespace nano;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;
using namespace eacp::GPU;
using namespace eacp::Graphics;
using namespace eacp::Testing;

namespace
{
struct ModelRenderView final : GPUView
{
    ModelRenderView(const Model& model,
                    const OrbitCamera& cameraToUse,
                    const RenderOptions& optionsToUse)
        : gpuModel(GpuModel::upload(model))
        , camera(cameraToUse)
        , options(optionsToUse)
    {
        setDepth(true);
        setSampleCount(1);
    }

    void render(Frame& frame) override
    {
        auto pass = frame.beginPass({options.clearColor});
        renderer.draw(pass,
                      gpuModel,
                      camera,
                      pixelFormatFor(frame.drawableFormat()),
                      sampleCount(),
                      options);
    }

    GpuModel gpuModel;
    OrbitCamera camera;
    RenderOptions options;
    Renderer renderer;
};

Image renderModel(const Model& model,
                  const OrbitCamera& camera,
                  const RenderOptions& options = {},
                  int size = 128)
{
    auto view = ModelRenderView {model, camera, options};
    view.setBounds({0.f, 0.f, static_cast<float>(size), static_cast<float>(size)});
    return view.renderToImage(1.f);
}

#ifdef BLENDER_OWN_ASSET_DIRECTORY
std::optional<Model> loadOwnAsset(std::string_view fileName)
{
    auto path = FilePath {BLENDER_OWN_ASSET_DIRECTORY} / fileName;
    auto result = importGltf(path);
    check(result.model.has_value(), result.error);
    return result.model;
}
#endif
} // namespace

auto tOrbitCameraFrameAndProjection =
    test("Render/OrbitCameraFrameAndProjection") = []
{
    auto bounds = Bounds {{-1.f, -2.f, -3.f}, {3.f, 2.f, 1.f}};
    auto camera = OrbitCamera {};
    camera.frame(bounds);

    check(length(camera.target - bounds.centre()) < 1e-4f);
    check(camera.distance > 0.f);
    check(camera.nearPlane > 0.f && camera.farPlane > camera.nearPlane);
    check(std::abs(length(camera.eyePosition() - camera.target) - camera.distance)
          < 1e-3f);

    auto yawBefore = camera.yaw;
    auto pitchBefore = camera.pitch;
    camera.orbit(24.f, -12.f);
    check(camera.yaw != yawBefore);
    check(camera.pitch != pitchBefore);
    check(std::abs(length(camera.eyePosition() - camera.target) - camera.distance)
          < 1e-3f);

    auto targetBefore = camera.target;
    camera.pan(30.f, 15.f, 400.f);
    check(length(camera.target - targetBefore) > 1e-4f);

    auto distanceBefore = camera.distance;
    camera.dolly(0.5f);
    check(camera.distance < distanceBefore);

    camera.frame(bounds);
    auto vp = camera.viewProjectionMatrix(1.f);
    auto clip = vp * Vec4 {camera.target.x, camera.target.y, camera.target.z, 1.f};
    check(clip.w > 0.f);

    auto ndc = Vec3 {clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
    check(std::abs(ndc.x) < 1e-3f);
    check(std::abs(ndc.y) < 1e-3f);
    check(ndc.z > 0.f && ndc.z < 1.f);
};

#ifdef BLENDER_OWN_ASSET_DIRECTORY
auto tCheckerCubeLitAndBackground = test("Render/CheckerCubeLitAndBackground") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = loadOwnAsset("CheckerCube.glb");
    if (!model)
        return;

    auto camera = OrbitCamera {};
    camera.frame(model->bounds);

    auto options = RenderOptions {};
    auto image = renderModel(*model, camera, options);
    check(image.isValid());
    if (!image.isValid())
        return;

    auto center = image.at(image.width() / 2, image.height() / 2);
    auto corner = image.at(2, 2);

    check(!isNearColor(center, options.clearColor, 0.03f));
    check(isNearColor(corner, options.clearColor, 0.03f));
};

auto tMirroredNodeNotCulled = test("Render/MirroredNodeNotCulled") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = loadOwnAsset("MirroredNode.glb");
    if (!model)
        return;

    auto camera = OrbitCamera {};
    camera.frame(model->bounds);
    camera.yaw = 0.f;
    camera.pitch = 0.f;

    auto options = RenderOptions {};
    auto image = renderModel(*model, camera, options);
    check(image.isValid());
    if (!image.isValid())
        return;

    auto center = image.at(image.width() / 2, image.height() / 2);
    check(!isNearColor(center, options.clearColor, 0.03f));
    check(center.g > center.r + 0.15f && center.g > center.b + 0.15f);
};

auto tMultiMaterialDistinctColors = test("Render/MultiMaterialDistinctColors") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = loadOwnAsset("MultiMaterial.glb");
    if (!model)
        return;

    auto camera = OrbitCamera {};
    camera.frame(model->bounds);
    camera.yaw = 0.f;
    camera.pitch = 0.f;

    auto image = renderModel(*model, camera);
    check(image.isValid());
    if (!image.isValid())
        return;

    auto y = image.height() / 2;
    auto left = image.at(image.width() * 3 / 8, y);
    auto right = image.at(image.width() * 5 / 8, y);

    check(left.r > left.b + 0.25f);
    check(right.b > right.r + 0.25f);
};

auto tAlphaMaskCutout = test("Render/AlphaMaskCutout") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = loadOwnAsset("AlphaMaskAndBlend.glb");
    if (!model)
        return;

    auto camera = OrbitCamera {};
    camera.frame(model->bounds);
    camera.yaw = 0.f;
    camera.pitch = 0.f;

    auto options = RenderOptions {};
    auto image = renderModel(*model, camera, options);
    check(image.isValid());
    if (!image.isValid())
        return;

    auto center = image.at(image.width() / 2, image.height() / 2);
    check(isNearColor(center, options.clearColor, 0.03f));

    auto foundYellowBorder = false;
    auto y = image.height() / 2;

    for (int x = image.width() / 2 + 1; x < image.width() - 4; ++x)
    {
        auto pixel = image.at(x, y);

        if (pixel.r > 0.3f && pixel.g > 0.3f && pixel.r > pixel.b + 0.2f
            && pixel.g > pixel.b + 0.2f)
        {
            foundYellowBorder = true;
            break;
        }
    }

    check(foundYellowBorder);
};

auto tDoubleSidedBackfaceVisible = test("Render/DoubleSidedBackfaceVisible") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = loadOwnAsset("DoubleSided.glb");
    if (!model)
        return;

    auto camera = OrbitCamera {};
    camera.frame(model->bounds);
    camera.yaw = eacp::Maths::pi;
    camera.pitch = 0.f;

    auto options = RenderOptions {};
    auto image = renderModel(*model, camera, options);
    check(image.isValid());
    if (!image.isValid())
        return;

    auto center = image.at(image.width() / 2, image.height() / 2);
    check(!isNearColor(center, options.clearColor, 0.03f));
    check(center.g > center.r + 0.15f && center.b > center.r + 0.15f);
};
#endif
