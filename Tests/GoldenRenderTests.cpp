#include "GoldenImages.h"

#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <NanoTest/NanoTest.h>
#include <eacp/GPU/GPU.h>

#include <optional>
#include <string_view>

using namespace nano;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;
using eacp::GPU::Device;
using eacp::GPU::Frame;
using eacp::GPU::GPUView;
using eacp::Graphics::Image;

namespace
{
struct CameraAngles
{
    float yaw = 0.f;
    float pitch = 0.f;
};

struct GoldenView final : GPUView
{
    GoldenView(const Model& model,
               const RenderOptions& optionsToUse,
               const CameraAngles& angles)
        : gpuModel(GpuModel::upload(model))
        , options(optionsToUse)
    {
        setSampleCount(1);
        camera.frame(gpuModel.bounds);
        camera.yaw = angles.yaw;
        camera.pitch = angles.pitch;
        renderer.setEnvironment(EnvironmentLighting::neutral());
    }

    void render(Frame& frame) override
    {
        renderer.render(frame, gpuModel, camera, options);
    }

    GpuModel gpuModel;
    OrbitCamera camera;
    RenderOptions options;
    Renderer renderer;
};

RenderOptions goldenOptions()
{
    auto options = RenderOptions {};
    options.sampleCount = 1;
    return options;
}

Image renderGolden(const Model& model,
                   const RenderOptions& options,
                   const CameraAngles& angles,
                   float width,
                   float height)
{
    auto view = GoldenView {model, options, angles};
    view.setBounds({0.f, 0.f, width, height});
    return view.renderToImage(1.f);
}

bool checkGolden(const Image& image, std::string_view name)
{
    check(image.isValid());
    return image.isValid() && GoldenImages::matchesGolden(image, name);
}

std::optional<Model> loadOwnAsset(std::string_view fileName)
{
    auto result = importGltf(FilePath {BLENDER_OWN_ASSET_DIRECTORY} / fileName);
    check(result.model.has_value());
    return result.model;
}

void checkOwnAssetGolden(std::string_view fileName, std::string_view name)
{
    if (!Device::shared().isValid())
        return;

    auto model = loadOwnAsset(fileName);
    if (!model)
        return;

    auto image = renderGolden(*model, goldenOptions(), {0.45f, 0.30f}, 160.f, 160.f);
    check(checkGolden(image, name));
}
} // namespace

auto tGoldenGrid = test("Golden/materialGridWithStudioSky") = []
{
    if (!Device::shared().isValid())
        return;

    auto options = goldenOptions();
    options.showSky = true;

    auto image = renderGolden(makeMaterialGrid(), options, {}, 256.f, 192.f);
    check(checkGolden(image, "MaterialGridStudio"));
};

auto tGoldenGridDirect = test("Golden/materialGridLitByTheDefaultRigOnly") = []
{
    if (!Device::shared().isValid())
        return;

    auto options = goldenOptions();
    options.environmentIntensity = 0.f;

    auto image = renderGolden(makeMaterialGrid(), options, {}, 256.f, 192.f);
    check(checkGolden(image, "MaterialGridDirectOnly"));
};

auto tGoldenChecker = test("Golden/checkerCube") = []
{ checkOwnAssetGolden("CheckerCube.glb", "CheckerCube"); };

auto tGoldenMultiMaterial = test("Golden/multiMaterial") = []
{ checkOwnAssetGolden("MultiMaterial.glb", "MultiMaterial"); };

auto tGoldenCompare = test("Golden/compareCountsPixelsOverTheThreshold") = []
{
    auto expected = Image {4, 4};
    auto actual = Image {4, 4};

    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
        {
            expected.set(x, y, {0.5f, 0.5f, 0.5f, 1.f});
            actual.set(x, y, {0.5f, 0.5f, 0.5f, 1.f});
        }

    actual.set(1, 2, {1.f, 0.5f, 0.5f, 1.f});

    auto comparison = GoldenImages::compareImages(actual, expected, 24);
    check(comparison.sizesMatch);
    check(comparison.maxError >= 127 && comparison.maxError <= 128);
    check(comparison.overThresholdFraction == 1.f / 16.f);
    check(!comparison.passes({}));

    auto same = GoldenImages::compareImages(expected, expected, 0);
    check(same.maxError == 0 && same.meanError == 0.f);
    check(same.passes({.meanError = 0.f,
                       .maxError = 0,
                       .pixelThreshold = 0,
                       .overThresholdFraction = 0.f}));

    check(!GoldenImages::compareImages(actual, Image {2, 2}, 24).sizesMatch);
};
