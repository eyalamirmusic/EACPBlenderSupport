// A web page that draws one golden scene in its canvas, reads the canvas back
// in the task that drew it, and compares that with each desktop backend's
// golden by the render suite's tolerance, so a browser's WebGPU is checked
// against Metal, Vulkan and D3D12 without the nested pump. It exits with 0
// when the backend family asked for matches.

#include "GoldenImages.h"
#include "GoldenScenes.h"

#include <eacp/Core/App/App.h>
#include <eacp/Core/App/Args.h>
#include <eacp/Core/Threads/Timer.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Graphics/Graphics.h>

#include <emscripten/em_js.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

// The page's half is GoldenPage.js; with `dump` the frame read back is also
// printed as a PNG data URL.
// clang-format off
EM_JS(void, goldenPageWatchCanvas, (int width, int height, int frames, bool dump),
      { Module.goldenPage.watch(width, height, frames, dump); });
EM_JS(bool, goldenPageHasCapture, (), { return Module.goldenPage.hasCapture(); });
EM_JS(void, goldenPageTakeCapture, (std::uint8_t* destination),
      { Module.goldenPage.take(destination); });
EM_JS(double, goldenPagePixelRatio, (), { return Module.goldenPage.pixelRatio(); });
EM_JS(void, goldenPagePrintBrowser, (), { Module.goldenPage.printBrowser(); });
// clang-format on

namespace GoldenPage
{
using namespace eacp;
using eacp::Graphics::Image;

struct Settings
{
    std::string scene;
    std::string family = "metal";
    int frames = 30;
    double timeoutSeconds = 30.0;
    bool dump = false;
};

constexpr auto families = Array<std::string_view, 3> {"metal", "vulkan", "d3d12"};

Image captured(int width, int height)
{
    auto pixels = Graphics::ImageData {};
    pixels.resize(static_cast<std::size_t>(width * height * 4));
    goldenPageTakeCapture(pixels.data());
    return Image {width, height, std::move(pixels)};
}

// Prints the comparison with every family's golden and answers whether the
// one asked for matched.
bool compareWithGoldens(const Image& image, const Settings& settings)
{
    auto tolerance = GoldenImages::toleranceOnThisDevice();
    auto matched = false;

    for (auto family: families)
    {
        auto golden = GoldenImages::loadGolden(family, settings.scene);

        if (!golden.isValid())
        {
            Console::print(Strings::format(
                "GoldenPage {} (webgpu vs {}): no golden", settings.scene, family));
            continue;
        }

        auto comparison =
            GoldenImages::compareImages(image, golden, tolerance.pixelThreshold);
        auto passed = comparison.passes(tolerance);

        Console::print(Strings::format("GoldenPage {} (webgpu vs {}): {} [{}]",
                                       settings.scene,
                                       family,
                                       comparison.describe(),
                                       passed ? "PASS" : "FAIL"));

        if (family == settings.family)
            matched = passed;
    }

    return matched;
}

struct Content final : Graphics::View
{
    explicit Content(const GoldenScenes::Scene& scene)
        : sceneView(scene)
    {
        auto ratio = static_cast<float>(goldenPagePixelRatio());
        sceneView.setContinuous(true);
        sceneView.setBounds({0.f,
                             0.f,
                             static_cast<float>(scene.width) / ratio,
                             static_cast<float>(scene.height) / ratio});
        addSubview(sceneView);
    }

    GoldenScenes::SceneView sceneView;
};

struct App
{
    App(GoldenScenes::Scene sceneToUse, const Settings& settingsToUse)
        : scene(std::move(sceneToUse))
        , settings(settingsToUse)
        , content(scene)
        , window(content,
                 {.title = "Golden page " + settings.scene,
                  .width = scene.width + 40,
                  .height = scene.height + 40})
    {
        goldenPageWatchCanvas(
            scene.width, scene.height, settings.frames, settings.dump);
    }

    void poll()
    {
        if (goldenPageHasCapture())
            return finish(
                compareWithGoldens(captured(scene.width, scene.height), settings));

        waited = waited + pollInterval;

        if (static_cast<double>(waited.count) > settings.timeoutSeconds * 1000.0)
        {
            Console::print(Strings::format(
                "GoldenPage {}: no {}x{} frame was presented within {} s",
                settings.scene,
                scene.width,
                scene.height,
                settings.timeoutSeconds));
            finish(false);
        }
    }

    void finish(bool passed)
    {
        if (finished)
            return;

        finished = true;
        Apps::quit(passed ? 0 : 1);
    }

    static constexpr auto pollInterval = Time::MS {100};

    GoldenScenes::Scene scene;
    Settings settings;
    Content content;
    Graphics::Window window;
    Time::MS waited {0};
    bool finished = false;
    Threads::Timer timer {[this] { poll(); }, pollInterval};
};
} // namespace GoldenPage

int main(int argc, char** argv)
{
    auto settings = GoldenPage::Settings {};

    auto cli = eacp::Args::Parser {
        "GoldenPage",
        "Draws a golden scene in the page and compares it with the desktop goldens."};
    cli.positional(settings.scene, "scene", "the golden's name, such as LitRoom");
    cli.option("--family",
               settings.family,
               "the backend whose golden decides the exit code: metal, vulkan "
               "or d3d12");
    cli.option("--frames", settings.frames, "frames to draw before reading back");
    cli.option("--timeout", settings.timeoutSeconds, "seconds to wait for them");
    cli.flag("--dump", settings.dump, "print the frame read back as a PNG data URL");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    goldenPagePrintBrowser();

    if (!eacp::GPU::Device::shared().isValid())
    {
        eacp::Console::print("GoldenPage: no WebGPU device");
        return 1;
    }

    eacp::Console::print(eacp::Strings::format(
        "GoldenPage: adapter {}{}",
        eacp::GPU::Device::shared().name(),
        GoldenImages::drawsOnSoftwareRasteriser() ? " (software rasteriser)" : ""));

    auto result = GoldenScenes::makeScene(settings.scene);

    if (!result.scene)
    {
        eacp::Console::print(eacp::Strings::format("GoldenPage: {}", result.error));
        return 1;
    }

    return eacp::Apps::run<GoldenPage::App>(std::move(*result.scene), settings);
}
