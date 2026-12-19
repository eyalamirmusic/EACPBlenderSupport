#include "GoldenImages.h"

#include <VaultExhibits.h>
#include <VaultLook.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Core/Utils/Environment.h>
#include <eacp/GPU/GPU.h>

#include <optional>

// One close-up per exhibit of the Vault demo's scene (Assets/Vault.glb), at
// its pose at rest, drawn as the demo draws a still (makeStillVaultOptions,
// ray traced, a few frames for the denoisers to settle): each material in the
// light it is shown in, against Goldens/<backend>/.
namespace
{
using namespace nano;
using namespace VaultDemo;
using eacp::GPU::Device;

constexpr auto goldenWidth = 256;
constexpr auto goldenHeight = 192;

// Enough frames for the ray-traced effects' denoisers to settle.
constexpr auto settleFrames = 6;

const Model* vaultModel()
{
    static const auto loaded = []
    {
        auto result =
            importModel(FilePath {EACP_MODELS_OWN_ASSET_DIRECTORY} / "Vault.glb");
        return result.model;
    }();

    return loaded ? &*loaded : nullptr;
}

void checkExhibitGolden(int index)
{
    if (!Device::shared().isValid())
        return;

    const auto* model = vaultModel();
    check(model != nullptr, "Vault.glb loads");
    if (model == nullptr)
        return;

    const auto& exhibit = vaultExhibits()[index];
    auto worlds = worldMatrices(*model);
    auto camera = exhibitCamera(*model, worlds, exhibit);
    check(camera.has_value(), exhibit.node);
    if (!camera)
        return;

    auto view = ModelImageView {GpuModel::upload(*model),
                                camera->sceneCamera(),
                                makeStillVaultOptions(VaultQuality::Full)};
    auto environment = EnvironmentSettings {};
    environment.useGpuMipGeneration =
        !eacp::getEnvFlag("EACP_MODELS_DRAWN_ENVIRONMENT_MIPS");
    view.renderer.setEnvironment(makeVaultEnvironment(environment));

    auto image = eacp::Graphics::Image {};

    for (int frame = 0; frame < settleFrames; ++frame)
        image = view.renderImage(goldenWidth, goldenHeight);

    auto name = eacp::Strings::format("Vault{}", exhibit.name);
    check(image.isValid(), name);
    if (image.isValid())
        check(GoldenImages::matchesGolden(image, name), name);
}
} // namespace

// Named with a dot, not a slash, so that each exhibit is a ctest entry of its
// own under the suite's GROUP_BY PREFIX: together they take over 5 s.
auto tVaultCarPaint =
    test("VaultGolden.carPaintSculpture") = [] { checkExhibitGolden(0); };

auto tVaultVelvet =
    test("VaultGolden.velvetCushion") = [] { checkExhibitGolden(1); };

auto tVaultBrushedSteel =
    test("VaultGolden.brushedSteelWatch") = [] { checkExhibitGolden(2); };

auto tVaultBeetle =
    test("VaultGolden.beetleAndSoapFilm") = [] { checkExhibitGolden(3); };

auto tVaultDiamond = test("VaultGolden.diamond") = [] { checkExhibitGolden(4); };

auto tVaultJade = test("VaultGolden.jadeLantern") = [] { checkExhibitGolden(5); };
