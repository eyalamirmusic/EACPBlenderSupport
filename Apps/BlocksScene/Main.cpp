#include "BlocksSceneView.h"

#include <eacp/Core/App/Args.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>

namespace
{
struct OrbitingSceneView final : BlocksSceneDemo::BlocksSceneView
{
    OrbitingSceneView() { setOrbiting(true); }
};

int runCheck()
{
    if (!eacp::GPU::Device::shared().isValid())
    {
        eacp::Console::print("BlocksScene --check: no GPU device");
        return 1;
    }

    auto view = BlocksSceneDemo::BlocksSceneView {};
    auto image = view.renderImage(480, 320);

    if (!image.isValid())
    {
        eacp::Console::print("BlocksScene --check: the render came back empty");
        return 1;
    }

    const auto& scenePass = view.getScenePass();
    eacp::Console::print(eacp::Strings::format(
        "BlocksScene --check: {} instances in {} draws, {} culled; {} shadow casters",
        scenePass.numInstances,
        scenePass.runs.size(),
        scenePass.numCulled,
        view.getShadowPass().numInstances));

    return scenePass.numCulled > 0 && !scenePass.runs.empty() ? 0 : 1;
}
} // namespace

int main(int argc, char** argv)
{
    auto checkOnly = false;

    auto cli = eacp::Args::Parser {
        "BlocksScene",
        "A scene assembled from blender-support-blocks: instanced meshes, a "
        "shadow map, stylised lighting, haze and a gradient sky."};
    cli.flag("--check", checkOnly, "render one frame headlessly and verify it");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    if (checkOnly)
        return runCheck();

    auto options = eacp::Graphics::WindowOptions {.title = "Blocks Scene",
                                                  .width = 1100,
                                                  .height = 720,
                                                  .minWidth = 480,
                                                  .minHeight = 320};

    return eacp::Graphics::runWindowedApp<OrbitingSceneView>(options);
}
