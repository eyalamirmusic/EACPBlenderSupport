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

SceneSettings settingsWithCascades(Blocks::ShadowFilter filter)
{
    auto settings = SceneSettings {};
    settings.shadowKind = SceneShadowKind::Cascades;
    settings.cascades.filter = filter;
    return settings;
}

Image renderScene(BlocksSceneView& view)
{
    return view.renderImage(imageWidth, imageHeight);
}

// Ground beside a shadow point, across the shadow from it: lit whatever
// cascade reads it.
Vec3 besideTheShadow(const Vec3& point, float side)
{
    return point + Vec3 {0.35f, 0.f, -0.5f} * (side * 2.f);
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

auto tCascadesNearAndFar = test("BlocksRender/cascadesShadeNearAndFar") = []
{
    if (!Device::shared().isValid())
        return;

    auto unshadowedView =
        BlocksSceneView {settingsWithCascades(Blocks::ShadowFilter::Off)};
    auto unshadowed = renderScene(unshadowedView);

    auto cascadedView =
        BlocksSceneView {settingsWithCascades(Blocks::ShadowFilter::Taps16)};
    auto cascaded = renderScene(cascadedView);

    auto singleMapView = BlocksSceneView {};
    auto singleMap = renderScene(singleMapView);

    saveForInspection(cascaded, "Cascades");
    saveForInspection(singleMap, "CascadesSingleMapForComparison");

    auto nearPoint = cascadedView.getPillarShadowPoint();
    auto farPoint = cascadedView.getFarWallShadowPoint();
    auto openPoint = BlocksSceneView::getOpenGroundPoint();

    auto litNear = brightnessAt(unshadowed, unshadowedView, nearPoint);
    auto litFar = brightnessAt(unshadowed, unshadowedView, farPoint);
    auto shadedNear = brightnessAt(cascaded, cascadedView, nearPoint);
    auto shadedFar = brightnessAt(cascaded, cascadedView, farPoint);
    auto singleMapFar = brightnessAt(singleMap, singleMapView, farPoint);

    check(litNear - shadedNear > 0.1f,
          eacp::Strings::format(
              "the near pillar's shadow {:.3f} -> {:.3f}", litNear, shadedNear));
    check(litFar - shadedFar > 0.05f,
          eacp::Strings::format(
              "the far post's shadow {:.3f} -> {:.3f}", litFar, shadedFar));
    check(std::abs(brightnessAt(cascaded, cascadedView, openPoint)
                   - brightnessAt(unshadowed, unshadowedView, openPoint))
              < 0.02f,
          "open ground keeps its light");
    check(std::abs(singleMapFar - litFar) < 0.02f,
          eacp::Strings::format("the single map does not reach the far wall: {:.3f}",
                                singleMapFar));

    const auto& map = cascadedView.getCascadedShadowMap();
    check(map.getNumCascades() == Blocks::maxCascades);

    for (int cascade = 0; cascade < map.getNumCascades(); ++cascade)
        check(cascadedView.getCascadePass(cascade).numInstances > 0,
              eacp::Strings::format("cascade {} draws casters", cascade));

    check(cascadedView.getCascadePass(0).numCulled > 0,
          "the nearest cascade culls what is outside it");
    check(cascadedView.getViewDepthOf(farPoint) > map.getCascade(2).farDistance,
          "the far shadow is read from the last cascade");
};

auto tCascadeSelection = test("BlocksRender/theCascadeIsPickedByViewDepth") = []
{
    if (!Device::shared().isValid())
        return;

    auto probe = BlocksSceneView {};
    auto nearPoint = probe.getPillarShadowPoint();
    auto farPoint = probe.getFarWallShadowPoint();
    auto farDepth = probe.getViewDepthOf(farPoint);

    auto unshadowedView =
        BlocksSceneView {settingsWithCascades(Blocks::ShadowFilter::Off)};
    auto unshadowed = renderScene(unshadowedView);
    auto litNear = brightnessAt(unshadowed, unshadowedView, nearPoint);
    auto litFar = brightnessAt(unshadowed, unshadowedView, farPoint);

    auto shortSettings = settingsWithCascades(Blocks::ShadowFilter::Taps9);
    shortSettings.cascades.shadowDistance = farDepth - 12.f;
    shortSettings.cascades.blendBand = 0.f;
    auto shortView = BlocksSceneView {shortSettings};
    auto shortReach = renderScene(shortView);
    saveForInspection(shortReach, "CascadesShortReach");

    check(litNear - brightnessAt(shortReach, shortView, nearPoint) > 0.1f,
          "the near shadow is inside the cascades");
    check(std::abs(brightnessAt(shortReach, shortView, farPoint) - litFar) < 0.02f,
          "past the last cascade everything is lit");
    check(shortView.getViewDepthOf(farPoint)
              > shortView.getCascadedShadowMap().getCascade(3).farDistance,
          "the far wall is past the last cascade");

    auto oneSettings = settingsWithCascades(Blocks::ShadowFilter::Taps9);
    oneSettings.cascades.numCascades = 1;
    oneSettings.cascades.shadowDistance = farDepth + 12.f;
    auto oneView = BlocksSceneView {oneSettings};
    auto oneCascade = renderScene(oneView);
    saveForInspection(oneCascade, "CascadesOne");

    check(oneView.getCascadedShadowMap().getNumCascades() == 1);
    check(litNear - brightnessAt(oneCascade, oneView, nearPoint) > 0.1f,
          "one cascade shades near");
    check(litFar - brightnessAt(oneCascade, oneView, farPoint) > 0.05f, "and far");
};

auto tCascadeSeam = test("BlocksRender/aShadowAcrossASplitShowsNoSeam") = []
{
    if (!Device::shared().isValid())
        return;

    auto probe = BlocksSceneView {};
    auto camera = probe.getCamera();
    auto lowPoint = probe.getPillarShadowPointAtHeight(1.6f);
    auto highPoint = probe.getPillarShadowPointAtHeight(3.4f);
    auto split =
        (probe.getViewDepthOf(lowPoint) + probe.getViewDepthOf(highPoint)) * 0.5f;

    check(probe.getViewDepthOf(lowPoint) < split - 0.2f
              && probe.getViewDepthOf(highPoint) > split + 0.2f,
          "the two points lie either side of the split");

    auto unshadowedView =
        BlocksSceneView {settingsWithCascades(Blocks::ShadowFilter::Off)};
    auto unshadowed = renderScene(unshadowedView);

    for (auto blendBand: {0.f, 0.25f})
    {
        auto settings = settingsWithCascades(Blocks::ShadowFilter::Taps16);
        settings.cascades.numCascades = 2;
        settings.cascades.splitBlend = 0.f;
        settings.cascades.shadowDistance = 2.f * split - camera.nearPlane;
        settings.cascades.blendBand = blendBand;

        auto view = BlocksSceneView {settings};
        auto image = renderScene(view);
        auto name = eacp::Strings::format("CascadeSeam{}",
                                          static_cast<int>(blendBand * 100.f));
        saveForInspection(image, name);

        auto firstEnd = view.getCascadedShadowMap().getCascade(0).farDistance;
        check(std::abs(firstEnd - split) < 0.01f,
              eacp::Strings::format("{}: the split falls mid-shadow", name));

        auto low = brightnessAt(image, view, lowPoint);
        auto high = brightnessAt(image, view, highPoint);
        auto litLow = brightnessAt(unshadowed, unshadowedView, lowPoint);
        auto litHigh = brightnessAt(unshadowed, unshadowedView, highPoint);

        check(litLow - low > 0.1f && litHigh - high > 0.1f,
              eacp::Strings::format("{}: shaded either side, {:.3f} -> {:.3f} and "
                                    "{:.3f} -> {:.3f}",
                                    name,
                                    litLow,
                                    low,
                                    litHigh,
                                    high));
        check(std::abs((litLow - low) - (litHigh - high)) < 0.06f,
              eacp::Strings::format("{}: as dark either side", name));

        for (auto point: {lowPoint, highPoint})
            for (auto side: {-1.f, 1.f})
            {
                auto beside = besideTheShadow(point, side);
                check(std::abs(brightnessAt(image, view, beside)
                               - brightnessAt(unshadowed, unshadowedView, beside))
                          < 0.02f,
                      eacp::Strings::format("{}: lit beside the shadow", name));
            }
    }
};
