#include "GoldenImages.h"
#include "GoldenScenes.h"
#include "LargeShaderDevice.h"

#include <NanoTest/NanoTest.h>
#include <eacp/GPU/GPU.h>

#include <string_view>

using namespace nano;
using eacp::GPU::Device;
using eacp::Graphics::Image;

namespace
{
void checkSceneGolden(std::string_view name)
{
    if (!Device::shared().isValid())
        return;

    auto result = GoldenScenes::makeScene(name);
    check(result.scene.has_value(), result.error);
    if (!result.scene)
        return;

    auto image = GoldenScenes::renderScene(*result.scene);
    check(image.isValid(), name);
    if (image.isValid())
        check(GoldenImages::matchesGolden(image, name), name);
}

void checkLargeSceneGolden(std::string_view name)
{
    if (drawsLargeShaders())
        checkSceneGolden(name);
}
} // namespace

auto tGoldenGrid = test("Golden/materialGridWithStudioSky") = []
{ checkLargeSceneGolden("MaterialGridStudio"); };

auto tGoldenGridDirect = test("Golden/materialGridLitByTheDefaultRigOnly") = []
{ checkLargeSceneGolden("MaterialGridDirectOnly"); };

auto tGoldenChecker =
    test("Golden/checkerCube") = [] { checkLargeSceneGolden("CheckerCube"); };

auto tGoldenMultiMaterial =
    test("Golden/multiMaterial") = [] { checkLargeSceneGolden("MultiMaterial"); };

auto tGoldenShadowedCube =
    test("Golden/shadowedCube") = [] { checkLargeSceneGolden("ShadowedCube"); };

auto tGoldenLitRoom =
    test("Golden/litRoomFromItsCamera") = [] { checkLargeSceneGolden("LitRoom"); };

// The layered materials, one sweep each from none to full.
auto tSheenGolden =
    test("LayeredGolden/sheen") = [] { checkSceneGolden("SheenSweep"); };

auto tAnisotropyGolden =
    test("LayeredGolden/anisotropy") = [] { checkSceneGolden("AnisotropySweep"); };

auto tIridescenceGolden =
    test("LayeredGolden/iridescence") = [] { checkSceneGolden("IridescenceSweep"); };

auto tDispersionGolden =
    test("LayeredGolden/dispersion") = [] { checkSceneGolden("DispersionSweep"); };

auto tDiffuseTransmissionGolden = test("LayeredGolden/diffuseTransmission") = []
{ checkSceneGolden("DiffuseTransmissionSweep"); };

auto tFlakesGolden = test("LayeredGolden/flakesUnderClearcoat") = []
{ checkSceneGolden("FlakesSweep"); };

auto tMultiscatterGolden = test("LayeredGolden/multiscatterMaterialGrid") = []
{ checkSceneGolden("MultiscatterGrid"); };

auto tRectLightGolden =
    test("AreaLightGolden/rectLight") = [] { checkLargeSceneGolden("RectLight"); };

auto tSoftSpotGolden = test("AreaLightGolden/softSpotShadow") = []
{ checkLargeSceneGolden("SoftSpotShadow"); };

#ifdef EACP_MODELS_SAMPLE_DIRECTORY
// The Khronos KHR_materials_* models from the front, as glTF-Sample-Viewer's
// screenshots show them.
auto tEmissiveGolden = test("ExtensionGolden/emissiveStrengthTest") = []
{ checkSceneGolden("EmissiveStrengthTest"); };

auto tUnlitGolden =
    test("ExtensionGolden/unlitTest") = [] { checkSceneGolden("UnlitTest"); };

auto tClearcoatGolden = test("ExtensionGolden/clearCoatTest") = []
{ checkSceneGolden("ClearCoatTest"); };

auto tSpecularGolden =
    test("ExtensionGolden/specularTest") = [] { checkSceneGolden("SpecularTest"); };

auto tTransmissionGolden = test("ExtensionGolden/transmissionTest") = []
{ checkSceneGolden("TransmissionTest"); };

auto tIorGolden =
    test("ExtensionGolden/iorTestGrid") = [] { checkSceneGolden("IORTestGrid"); };

auto tAttenuationGolden = test("ExtensionGolden/attenuationTest") = []
{ checkSceneGolden("AttenuationTest"); };
#endif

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

auto tSoftwareRasterisers = test("Golden/softwareRasterisersAreKnownByName") = []
{
    check(GoldenImages::isSoftwareRasteriser("llvmpipe (LLVM 23.1.2, 128 bits)"));
    check(GoldenImages::isSoftwareRasteriser("Microsoft Basic Render Driver"));
    check(GoldenImages::isSoftwareRasteriser("google swiftshader"));
    check(!GoldenImages::isSoftwareRasteriser("Apple M4 Max"));
    check(!GoldenImages::isSoftwareRasteriser("NVIDIA GeForce RTX 5080"));
};

auto tDeviceTolerance = test("Golden/toleranceHoldsTheMeanOnEveryDevice") = []
{
    auto tolerance = GoldenImages::toleranceOnThisDevice();
    check(tolerance.meanError == GoldenImages::Tolerance {}.meanError);
    check(tolerance.pixelThreshold == GoldenImages::Tolerance {}.pixelThreshold);

    if (!GoldenImages::drawsOnSoftwareRasteriser())
        check(tolerance.maxError == GoldenImages::Tolerance {}.maxError);
};
