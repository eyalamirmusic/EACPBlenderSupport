#include "BlocksSceneView.h"

#include <BlenderSupportBlocks/Program/BlockVariants.h>
#include <eacp/Core/App/Args.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>

#include <string>

namespace
{
using BlocksSceneDemo::SceneSettings;
using BlocksSceneDemo::SceneShadowKind;

SceneSettings makeSettingsWithShadows(SceneShadowKind kind)
{
    auto settings = SceneSettings {};
    settings.shadowKind = kind;
    return settings;
}

template <SceneShadowKind kind>
struct OrbitingSceneView final : BlocksSceneDemo::BlocksSceneView
{
    OrbitingSceneView()
        : BlocksSceneView(makeSettingsWithShadows(kind))
    {
        setOrbiting(true);
    }
};

// Reported, not checked: whether the surface came precompiled, and how many of
// the overrides SceneShaderSet.cpp lists for it would.
std::string
    describeSurfacePrecompilation(const BlocksSceneDemo::BlocksSceneView& view)
{
    namespace Blocks = BlenderSupport::Blocks;

    auto variants = Blocks::makeBlockVariants(Blocks::listAllShadowFilters(),
                                              Blocks::listAllToneCurves());
    return eacp::Strings::format(
        "surface {}, {} of {} variants precompiled",
        view.isSurfacePrecompiled() ? "precompiled" : "compiled from source",
        view.countPrecompiledSurfaceVariants(variants),
        variants.size());
}

bool checkSingleMap()
{
    auto view = BlocksSceneDemo::BlocksSceneView {};
    auto image = view.renderImage(480, 320);

    if (!image.isValid())
    {
        eacp::Console::print("BlocksScene --check: the render came back empty");
        return false;
    }

    const auto& scenePass = view.getScenePass();
    eacp::Console::print(eacp::Strings::format(
        "BlocksScene --check: {} instances in {} draws, {} culled; {} shadow "
        "casters; {}",
        scenePass.numInstances,
        scenePass.runs.size(),
        scenePass.numCulled,
        view.getShadowPass().numInstances,
        describeSurfacePrecompilation(view)));

    return scenePass.numCulled > 0 && !scenePass.runs.empty();
}

bool checkCascades()
{
    auto view = BlocksSceneDemo::BlocksSceneView {
        makeSettingsWithShadows(SceneShadowKind::Cascades)};
    auto image = view.renderImage(480, 320);

    if (!image.isValid())
    {
        eacp::Console::print(
            "BlocksScene --check: the cascaded render came back empty");
        return false;
    }

    const auto& map = view.getCascadedShadowMap();
    auto casters = std::string {};
    auto everyCascadeCasts = map.getNumCascades() > 0;

    for (int cascade = 0; cascade < map.getNumCascades(); ++cascade)
    {
        const auto& pass = view.getCascadePass(cascade);
        everyCascadeCasts = everyCascadeCasts && pass.numInstances > 0;
        casters += eacp::Strings::format("{}{} to {:.1f}: {} casters, {} culled",
                                         cascade == 0 ? "" : "; ",
                                         cascade,
                                         map.getCascade(cascade).farDistance,
                                         pass.numInstances,
                                         pass.numCulled);
    }

    eacp::Console::print(
        eacp::Strings::format("BlocksScene --check: {} cascades ({}); {}",
                              map.getNumCascades(),
                              casters,
                              describeSurfacePrecompilation(view)));

    return everyCascadeCasts;
}

int runCheck()
{
    if (!eacp::GPU::Device::shared().isValid())
    {
        eacp::Console::print("BlocksScene --check: no GPU device");
        return 1;
    }

    auto singleMapPassed = checkSingleMap();
    auto cascadesPassed = checkCascades();
    return singleMapPassed && cascadesPassed ? 0 : 1;
}
} // namespace

int main(int argc, char** argv)
{
    auto checkOnly = false;
    auto cascades = false;

    auto cli = eacp::Args::Parser {
        "BlocksScene",
        "A scene assembled from blender-support-blocks: instanced meshes, a "
        "shadow map or cascaded shadows, stylised lighting, haze and a gradient "
        "sky."};
    cli.flag("--check", checkOnly, "render one frame headlessly and verify it");
    cli.flag("--cascades",
             cascades,
             "shadow the whole field with cascades rather than one map");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    if (checkOnly)
        return runCheck();

    auto options = eacp::Graphics::WindowOptions {.title = "Blocks Scene",
                                                  .width = 1100,
                                                  .height = 720,
                                                  .minWidth = 480,
                                                  .minHeight = 320};

    if (cascades)
        return eacp::Graphics::runWindowedApp<
            OrbitingSceneView<SceneShadowKind::Cascades>>(options);

    return eacp::Graphics::runWindowedApp<
        OrbitingSceneView<SceneShadowKind::SingleMap>>(options);
}
