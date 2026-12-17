#include "../Apps/BlocksScene/BlocksSceneView.h"

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <cmath>
#include <string_view>

using namespace nano;
using namespace BlocksSceneDemo;
using eacp::GPU::Device;
using eacp::Graphics::Color;
using eacp::Graphics::Image;

namespace BlocksRenderTests
{
namespace
{
constexpr auto imageWidth = 480;
constexpr auto imageHeight = 320;

float brightnessOf(const Color& colour)
{
    return (colour.r + colour.g + colour.b) / 3.f;
}

float averageBrightness(const Image& image)
{
    auto total = 0.f;

    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            total += brightnessOf(image.at(x, y));

    return total / static_cast<float>(image.width() * image.height());
}

// The mean colour of the 3x3 pixels around where a world point lands.
Color colourAt(const Image& image, const BlocksSceneView& view, const Vec3& point)
{
    auto aspect = static_cast<float>(imageWidth) / static_cast<float>(imageHeight);
    auto clip =
        view.getViewProjection(aspect) * Vec4 {point.x, point.y, point.z, 1.f};
    auto x = static_cast<int>((clip.x / clip.w * 0.5f + 0.5f) * image.width());
    auto y = static_cast<int>((0.5f - clip.y / clip.w * 0.5f) * image.height());

    auto sum = Color {0.f, 0.f, 0.f, 0.f};

    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
        {
            auto pixel = image.at(x + dx, y + dy);
            sum.r += pixel.r / 9.f;
            sum.g += pixel.g / 9.f;
            sum.b += pixel.b / 9.f;
        }

    return sum;
}

float brightnessAt(const Image& image,
                   const BlocksSceneView& view,
                   const Vec3& point)
{
    return brightnessOf(colourAt(image, view, point));
}

float distanceBetween(const Color& a, const Color& b)
{
    auto dr = a.r - b.r;
    auto dg = a.g - b.g;
    auto db = a.b - b.b;
    return std::sqrt(dr * dr + dg * dg + db * db);
}

void saveForInspection(const Image& image, std::string_view name)
{
    auto directory = eacp::FilePath {BLENDER_GOLDEN_OUTPUT_DIRECTORY} / "Blocks";
    eacp::Files::createDirectories(directory);
    image.save(directory / eacp::Strings::format("{}.png", name));
}

SceneSettings settingsWithFilter(Blocks::ShadowFilter filter)
{
    auto settings = SceneSettings {};
    settings.shadows.filter = filter;
    return settings;
}

Image renderScene(BlocksSceneView& view)
{
    return view.renderImage(imageWidth, imageHeight);
}
} // namespace
} // namespace BlocksRenderTests

using namespace BlocksRenderTests;

auto tScene = test("BlocksRender/aSceneOfBlocksDraws") = []
{
    if (!Device::shared().isValid())
        return;

    auto view = BlocksSceneView {};
    auto image = renderScene(view);
    check(image.isValid());

    if (!image.isValid())
        return;

    saveForInspection(image, "Scene");

    const auto& pass = view.getScenePass();
    check(pass.runs.size() == 3, "ground, cubes and spheres: one draw each");
    check(averageBrightness(image) > 0.2f);

    auto sky = image.at(imageWidth / 2, 4);
    auto ground = colourAt(image, view, BlocksSceneView::getOpenGroundPoint());
    check(sky.b > sky.r, "a blue sky at the top");
    check(ground.g > ground.b, "green ground in front");
};

auto tCulling = test("BlocksRender/cullingDropsWhatTheCameraCannotSee") = []
{
    if (!Device::shared().isValid())
        return;

    auto view = BlocksSceneView {};
    auto culled = renderScene(view);
    const auto& pass = view.getScenePass();
    auto total = view.getInstances().getTotalInstances();

    check(pass.numCulled >= 13, "the row behind the camera");
    check(pass.numInstances + pass.numCulled == total);

    auto aspect = static_cast<float>(imageWidth) / static_cast<float>(imageHeight);
    auto frustum =
        Blocks::Frustum::fromViewProjection(view.getViewProjection(aspect));
    auto expected = Blocks::GatheredInstances<SceneInstance> {};
    Blocks::gatherVisibleInstances(view.getInstances(),
                                   view.getMeshSpheres(),
                                   &frustum,
                                   Blocks::InstanceData::TransformsAndAttributes,
                                   expected);
    check(pass.runs == expected.runs, "the GPU draws what the CPU kept");

    auto settings = SceneSettings {};
    settings.cullInstances = false;
    view.setSettings(settings);
    auto everything = renderScene(view);
    check(view.getScenePass().numCulled == 0);
    check(view.getScenePass().numInstances == total);

    auto difference =
        std::abs(averageBrightness(everything) - averageBrightness(culled));
    check(difference < 1e-3f, "culling changes nothing on screen");
};

auto tShadows = test("BlocksRender/everyFilterDarkensThePillarsShadow") = []
{
    if (!Device::shared().isValid())
        return;

    auto unshadowedView =
        BlocksSceneView {settingsWithFilter(Blocks::ShadowFilter::Off)};
    auto unshadowed = renderScene(unshadowedView);
    auto shadowPoint = unshadowedView.getPillarShadowPoint();
    auto openPoint = BlocksSceneView::getOpenGroundPoint();
    auto litBrightness = brightnessAt(unshadowed, unshadowedView, shadowPoint);
    auto openBrightness = brightnessAt(unshadowed, unshadowedView, openPoint);

    for (auto filter: {Blocks::ShadowFilter::Single,
                       Blocks::ShadowFilter::Taps4,
                       Blocks::ShadowFilter::Taps9,
                       Blocks::ShadowFilter::Taps16})
    {
        auto view = BlocksSceneView {settingsWithFilter(filter)};
        auto image = renderScene(view);
        auto shadowed = brightnessAt(image, view, shadowPoint);
        auto open = brightnessAt(image, view, openPoint);
        auto name = eacp::Strings::format("Shadow{}", static_cast<int>(filter));

        saveForInspection(image, name);
        check(view.getShadowPass().numInstances > 0, "casters drawn");
        check(litBrightness - shadowed > 0.1f,
              eacp::Strings::format("{}: the shadow darkens {:.3f} -> {:.3f}",
                                    name,
                                    litBrightness,
                                    shadowed));
        check(std::abs(open - openBrightness) < 0.02f,
              eacp::Strings::format("{}: open ground keeps its light", name));
    }
};

auto tResize = test("BlocksRender/theShadowMapResizesBetweenFrames") = []
{
    if (!Device::shared().isValid())
        return;

    auto view = BlocksSceneView {};
    auto shadowPoint = view.getPillarShadowPoint();
    auto large = renderScene(view);

    auto settings = view.getSettings();
    settings.shadows.size = 512;
    settings.shadows.filter = Blocks::ShadowFilter::Taps4;
    view.setSettings(settings);
    auto small = renderScene(view);

    auto openPoint = BlocksSceneView::getOpenGroundPoint();
    check(brightnessAt(small, view, openPoint)
              - brightnessAt(small, view, shadowPoint)
          > 0.1f);
    check(std::abs(brightnessAt(large, view, shadowPoint)
                   - brightnessAt(small, view, shadowPoint))
          < 0.1f);
};

auto tHaze = test("BlocksRender/hazeTakesOverWithDistance") = []
{
    if (!Device::shared().isValid())
        return;

    auto view = BlocksSceneView {};
    auto image = renderScene(view);

    const auto& haze = view.getHaze().colour;
    auto hazeOnScreen = Color {std::pow(haze.x, 1.f / 2.2f),
                               std::pow(haze.y, 1.f / 2.2f),
                               std::pow(haze.z, 1.f / 2.2f)};

    auto nearGround = colourAt(image, view, BlocksSceneView::getOpenGroundPoint());
    auto farGround = colourAt(image, view, BlocksSceneView::getFarGroundPoint());

    check(distanceBetween(farGround, hazeOnScreen) + 0.1f
              < distanceBetween(nearGround, hazeOnScreen),
          "far ground fades toward the haze");
};

#if defined(BLENDER_BLOCKS_PRECOMPILED)
auto tPrecompiled = test("BlocksRender/theBlocksOwnProgramsArePrecompiled") = []
{
    if (!Device::shared().isValid())
        return;

    auto shadowMap = Blocks::ShadowMap {};
    auto caster = Blocks::ShadowCasterProgram<Blocks::PositionNormalVertex> {};
    caster.prepare(shadowMap.makeCasterPipeline());
    check(caster.isPrecompiled(), "the caster");

    auto packedCaster =
        Blocks::ShadowCasterProgram<Blocks::PackedPositionNormalVertex> {};
    packedCaster.prepare(shadowMap.makeCasterPipeline());
    check(packedCaster.isPrecompiled(), "the packed caster");

    auto sky = Blocks::GradientSkyProgram {};
    auto descriptor = GPU::RenderPipelineDescriptor {};
    descriptor.sampleCount = 1;
    sky.prepare(descriptor);

    for (auto curve: Blocks::listAllToneCurves())
    {
        auto values = GPU::OverrideValues {};
        Blocks::setToneCurve(values, curve);
        check(sky.isPrecompiled(values),
              eacp::Strings::format("the sky under curve {}",
                                    static_cast<int>(curve)));
    }
};
#endif

auto tToneCurves = test("BlocksRender/theToneCurveIsAPipelineOverride") = []
{
    if (!Device::shared().isValid())
        return;

    auto view = BlocksSceneView {};
    auto softShoulder = renderScene(view);

    auto settings = view.getSettings();
    settings.toneCurve = Blocks::ToneCurve::None;
    view.setSettings(settings);
    auto linear = renderScene(view);

    settings.toneCurve = Blocks::ToneCurve::Aces;
    view.setSettings(settings);
    auto aces = renderScene(view);

    settings.toneCurve = Blocks::ToneCurve::KhronosNeutral;
    view.setSettings(settings);
    auto neutral = renderScene(view);

    saveForInspection(linear, "ToneCurveNone");
    saveForInspection(aces, "ToneCurveAces");
    saveForInspection(neutral, "ToneCurveNeutral");

    check(averageBrightness(softShoulder) - averageBrightness(linear) > 0.1f,
          "gamma encoding brightens the picture");
    check(averageBrightness(aces) > averageBrightness(linear));
    check(averageBrightness(neutral) > averageBrightness(linear));
};
