#include "GoldenImages.h"
#include "GoldenScenes.h"

#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/GPU/GPU.h>

#include <cmath>
#include <optional>
#include <string_view>

using namespace nano;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;
using eacp::GPU::Device;
using eacp::Graphics::Image;

namespace ShadowRenderTests
{
namespace
{
using GoldenScenes::overheadCamera;
using GoldenScenes::shadowImageSize;
using GoldenScenes::shadowOptions;

struct Rendered
{
    Image image;
    ShadowFrame shadows;
};

Rendered renderShadowScene(const Model& model,
                           const Vector<PunctualLight>& lights,
                           bool shadows,
                           const SceneCamera& camera = overheadCamera())
{
    auto view =
        ModelImageView {GpuModel::upload(model), camera, shadowOptions(shadows)};
    replaceLights(view.gpuModel, lights);
    view.renderer.setEnvironment(EnvironmentLighting::neutral());
    auto image = view.renderImage(shadowImageSize, shadowImageSize);
    return {image, view.renderer.shadowFrame()};
}

float brightnessAt(const Image& image, const SceneCamera& camera, const Vec3& point)
{
    return brightness(pixelAt(image, camera.viewProjection(1.f), point));
}

// Where the cube's centre throws its shadow onto the ground.
Vec3 groundShadowOf(const Vec3& centre, const PunctualLight& light)
{
    auto travel = light.type == LightType::Directional ? light.direction
                                                       : centre - light.position;
    return centre + travel * (centre.y / -travel.y);
}

void checkCubeShadow(const PunctualLight& light, std::string_view name)
{
    if (!Device::shared().isValid())
        return;

    auto lights = Vector<PunctualLight> {light};
    auto camera = overheadCamera();
    auto lit = renderShadowScene(makeGroundAndCube(), lights, false);
    auto shadowed = renderShadowScene(makeGroundAndCube(), lights, true);
    check(lit.image.isValid() && shadowed.image.isValid());
    check(shadowed.shadows.hasMaps());

    if (!lit.image.isValid() || !shadowed.image.isValid())
        return;

    GoldenImages::saveRender(shadowed.image, name);

    auto under = groundShadowOf({0.f, 0.8f, 0.f}, light);
    auto open = Vec3 {-1.3f, 0.f, 1.2f};

    auto shadowLit = brightnessAt(lit.image, camera, under);
    auto shadowDark = brightnessAt(shadowed.image, camera, under);
    auto openLit = brightnessAt(lit.image, camera, open);
    auto openShadowed = brightnessAt(shadowed.image, camera, open);

    check(
        shadowLit - shadowDark > 0.2f,
        eacp::Strings::format("the ground under the cube darkens: {:.3f} -> {:.3f}",
                              shadowLit,
                              shadowDark));
    check(std::abs(openShadowed - openLit) < 0.02f, "open ground keeps its light");

    auto change = brightnessChange(lit.image, shadowed.image, 0.05f);
    check(change.darkened > 0.01f);
    check(change.largestBrightening < 0.02f, "shadows only take light away");
}

void checkNoAcne(const PunctualLight& light)
{
    if (!Device::shared().isValid())
        return;

    auto lights = Vector<PunctualLight> {light};
    auto lit = renderShadowScene(makeGroundAndCube(false), lights, false);
    auto shadowed = renderShadowScene(makeGroundAndCube(false), lights, true);
    check(shadowed.shadows.hasMaps());

    if (!lit.image.isValid() || !shadowed.image.isValid())
        return;

    auto change = brightnessChange(lit.image, shadowed.image, 3.f / 255.f);
    check(change.darkened < 0.002f,
          eacp::Strings::format("{:.3f}% of a flat lit plane darkened",
                                change.darkened * 100.f));
}
} // namespace
} // namespace ShadowRenderTests

using namespace ShadowRenderTests;

auto tSunShadow = test("Shadows/directionalLightShadowsTheGroundUnderTheCube") = []
{ checkCubeShadow(makeSunLight({1.f, -1.2f, 0.3f}), "CubeShadowSun"); };

auto tPointShadow = test("Shadows/pointLightShadowsTheGroundUnderTheCube") = []
{ checkCubeShadow(makePointLight({-1.f, 2.5f, 0.f}), "CubeShadowPoint"); };

auto tSpotShadow = test("Shadows/spotLightShadowsTheGroundUnderTheCube") = []
{
    checkCubeShadow(makeSpotLight({-1.f, 2.5f, 0.f}, {0.5f, 0.f, 0.f}),
                    "CubeShadowSpot");
};

auto tSunAcne = test("Shadows/flatPlaneUnderTheSunHasNoAcne") = []
{
    checkNoAcne(makeSunLight({0.7f, -0.7f, 0.2f}));
    checkNoAcne(makeSunLight({1.f, -0.35f, 0.2f}));
};

auto tLocalAcne = test("Shadows/flatPlaneUnderLocalLightsHasNoAcne") = []
{
    checkNoAcne(makePointLight({-0.5f, 1.5f, 0.3f}));
    checkNoAcne(makeSpotLight({-1.5f, 2.f, 1.f}, {0.f, 0.f, 0.f}));
};

auto tShadowsOff = test("Shadows/lightsThatCastNoShadowLeaveTheImageAsItWas") = []
{
    if (!Device::shared().isValid())
        return;

    auto light = makeSunLight({1.f, -1.2f, 0.3f});
    light.castsShadows = false;
    auto lights = Vector<PunctualLight> {light};

    auto off = renderShadowScene(makeGroundAndCube(), lights, false);
    auto on = renderShadowScene(makeGroundAndCube(), lights, true);
    check(!on.shadows.hasMaps());

    if (!off.image.isValid() || !on.image.isValid())
        return;

    auto same = GoldenImages::compareImages(on.image, off.image, 0);
    check(same.maxError == 0, same.describe());
};

auto tShadowFrame = test("Shadows/theFrameRecordsWhatItDrew") = []
{
    if (!Device::shared().isValid())
        return;

    auto lights =
        Vector<PunctualLight> {makeSunLight({1.f, -1.2f, 0.3f}),
                               makePointLight({-1.f, 2.5f, 0.f}),
                               makeSpotLight({-1.f, 2.5f, 0.f}, {0.5f, 0.f, 0.f})};
    auto rendered = renderShadowScene(makeGroundAndCube(), lights, true);

    check(rendered.shadows.cascades.size() == maxShadowCascades);
    check(rendered.shadows.spotViewProjections.size() == 1);
    check(rendered.shadows.pointRange.has_value());
    check(rendered.shadows.mapPasses == maxShadowCascades + 1 + cubeFaceCount);
    check(rendered.shadows.casterDraws == rendered.shadows.mapPasses * 2);
};

auto tInstancedShadows = test("Shadows/everyInstanceOfAnInstancedMeshCasts") = []
{
    if (!Device::shared().isValid())
        return;

    constexpr auto spacing = 1.2f;
    auto offsets = Array<float, 3> {-spacing, 0.f, spacing};
    auto model = makeGroundAndCube();
    for (auto x: offsets)
        model.nodes[1].instances.add(TRS {{x, 0.f, 0.f}, {}, {1.f, 1.f, 1.f}});

    auto light = makeSunLight({1.f, -1.2f, 0.3f});
    auto lights = Vector<PunctualLight> {light};
    auto camera = overheadCamera();
    auto lit = renderShadowScene(model, lights, false);
    auto shadowed = renderShadowScene(model, lights, true);
    check(shadowed.shadows.casterDraws == shadowed.shadows.mapPasses * 2,
          "the ground and one instanced draw per shadow map pass");

    if (!lit.image.isValid() || !shadowed.image.isValid())
        return;

    for (auto x: offsets)
    {
        auto under = groundShadowOf({x, 0.8f, 0.f}, light);
        auto before = brightnessAt(lit.image, camera, under);
        auto after = brightnessAt(shadowed.image, camera, under);
        check(before - after > 0.2f,
              eacp::Strings::format(
                  "instance at x = {:.1f} shadows the ground: {:.3f} -> {:.3f}",
                  x,
                  before,
                  after));
    }
};

// Every map kind (cascades, a spot layer, the point cube's faces) drawn from
// instanced casters, one of them mirrored, against the same scene with each
// instance a node of its own.
auto tInstancedShadowsMatch =
    test("Shadows/instancedCastersMatchPerInstanceCasters") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = makeGroundAndCube();
    auto& instances = model.nodes[1].instances;
    instances.add(TRS {{-1.2f, 0.f, 0.f}, {}, {1.f, 1.f, 1.f}});
    instances.add(TRS {{0.f, 0.2f, 0.f},
                       Quat::fromAxisAngle({0.f, 1.f, 0.f}, 0.7f),
                       {-1.f, 1.f, 1.f}});
    instances.add(TRS {{1.2f, 0.f, 0.3f}, {}, {0.7f, 1.4f, 0.7f}});

    auto lights =
        Vector<PunctualLight> {makeSunLight({1.f, -1.2f, 0.3f}),
                               makePointLight({-1.f, 2.5f, -0.6f}),
                               makeSpotLight({0.8f, 2.2f, 1.2f}, {0.f, 0.f, 0.f})};

    auto instanced = renderShadowScene(model, lights, true);
    auto expanded = renderShadowScene(expandInstances(model), lights, true);
    const auto& passes = instanced.shadows.mapPasses;
    check(instanced.shadows.casterDraws == passes * 3, "ground + two batches");
    check(expanded.shadows.casterDraws == expanded.shadows.mapPasses * 4);

    if (!instanced.image.isValid() || !expanded.image.isValid())
        return;

    auto comparison = GoldenImages::compareImages(
        instanced.image, expanded.image, GoldenImages::Tolerance {}.pixelThreshold);
    check(comparison.passes(GoldenImages::Tolerance {}), comparison.describe());
};
