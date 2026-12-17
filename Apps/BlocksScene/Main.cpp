#include "BlocksSceneView.h"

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

using BlocksSceneDemo::ProgramOwner;
using BlocksSceneDemo::ProgramPrecompilation;

// Whether this build compiled each owner's shader set ahead of time: not
// where eacp precompiles nothing (cross-compiling for iOS, Android or the
// web, or EACP_PRECOMPILE_SHADERS off), where every program compiles from
// source and nothing is required.
constexpr bool doesBuildPrecompileBlocksShaders()
{
#if defined(BLENDER_BLOCKS_PRECOMPILED)
    return true;
#else
    return false;
#endif
}

constexpr bool doesBuildPrecompileSceneShaders()
{
#if defined(BLOCKS_SCENE_PRECOMPILED)
    return true;
#else
    return false;
#endif
}

bool isPrecompilationRequiredFor(ProgramOwner owner)
{
    if (owner == ProgramOwner::Blocks)
        return doesBuildPrecompileBlocksShaders();

    return doesBuildPrecompileSceneShaders();
}

std::string describeProgramPrecompilation(const ProgramPrecompilation& program)
{
    auto loaded = program.loadedPrecompiled ? "precompiled" : "compiled from source";

    if (program.numVariants == 0)
        return eacp::Strings::format("{} {}", program.name, loaded);

    return eacp::Strings::format("{} {} ({} of {} variants precompiled)",
                                 program.name,
                                 loaded,
                                 program.numPrecompiledVariants,
                                 program.numVariants);
}

// Every program the frame drew with must have loaded precompiled, with every
// variant its owner's shader set lists, wherever the build precompiles that
// owner's set: one that compiled from source is a set that missed it.
bool checkProgramsArePrecompiled(const BlocksSceneDemo::BlocksSceneView& view)
{
    auto passed = true;
    auto described = std::string {};

    for (const auto& program: view.describeDrawnProgramPrecompilation())
    {
        auto required = isPrecompilationRequiredFor(program.owner);
        auto failed = required && !program.isFullyPrecompiled();
        passed = passed && !failed;
        described += eacp::Strings::format("{}{}{}",
                                           described.empty() ? "" : ", ",
                                           describeProgramPrecompilation(program),
                                           failed ? " - FAILED" : "");
    }

    eacp::Console::print(
        eacp::Strings::format("BlocksScene --check: {}", described));

    if (!passed)
        eacp::Console::print("BlocksScene --check: a program this build "
                             "precompiles compiled from source");

    return passed;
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
        "casters",
        scenePass.numInstances,
        scenePass.runs.size(),
        scenePass.numCulled,
        view.getShadowPass().numInstances));

    auto precompiled = checkProgramsArePrecompiled(view);
    return scenePass.numCulled > 0 && !scenePass.runs.empty() && precompiled;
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

    eacp::Console::print(eacp::Strings::format(
        "BlocksScene --check: {} cascades ({})", map.getNumCascades(), casters));

    auto precompiled = checkProgramsArePrecompiled(view);
    return everyCascadeCasts && precompiled;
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
