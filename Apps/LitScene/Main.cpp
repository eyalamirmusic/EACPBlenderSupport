#include "HeadlessCheck.h"
#include "LitSceneView.h"

#include <eacp/Core/App/Args.h>

int main(int argc, char** argv)
{
    auto checkOnly = false;
    auto file = std::optional<eacp::FilePath> {};
    auto saveDirectory = std::optional<eacp::FilePath> {};

    auto cli = eacp::Args::Parser {
        "LitScene",
        "A room lit by punctual lights with shadows, and a camera fly-through."};
    cli.flag("--check", checkOnly, "render known frames headlessly and verify them");
    cli.option("--save-frames",
               saveDirectory,
               "with --check, write the frames as PNGs here");
    cli.positional(
        file, "scene", "optional .glb, .gltf, .obj or .blend scene to open");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    if (checkOnly)
        return LitSceneDemo::runCheck(file, saveDirectory);

    auto options = eacp::Graphics::WindowOptions {.title = "Lit Scene",
                                                  .width = 1100,
                                                  .height = 720,
                                                  .minWidth = 480,
                                                  .minHeight = 320};

    return eacp::Graphics::runWindowedApp<LitSceneDemo::LitSceneView>(options, file);
}
