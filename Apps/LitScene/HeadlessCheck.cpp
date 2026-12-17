#include "HeadlessCheck.h"

#include "LitSceneView.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

namespace LitSceneDemo
{
namespace
{
constexpr auto checkWidth = 320;
constexpr auto checkHeight = 240;
constexpr auto darkenThreshold = 0.03f;

void saveFrame(const Graphics::Image& image,
               const std::optional<FilePath>& directory,
               const std::string& label)
{
    if (!directory || !image.isValid())
        return;

    Files::createDirectories(*directory);
    image.save(*directory / Strings::format("LitScene-{}.png", label));
}

void report(const std::string& line, bool passed)
{
    Console::print(Strings::format("  {:<58} [{}]", line, passed ? "PASS" : "FAIL"));
}

Graphics::Image renderWithShadows(LitSceneView& view, bool shadows)
{
    view.options.shadows.enabled = shadows;
    return view.renderToImage(1.f);
}

void showOverview(LitSceneView& view)
{
    view.camera.stopFollowing();
    view.camera.orbit.frame(view.gpuModel.bounds,
                            {.yaw = 0.35f, .pitch = 0.45f, .zoom = 0.8f});
}

// The centre of the first node named "LampPanel", the room's emissive panel.
std::optional<Vec3> lampPanelCentre(const Model& model)
{
    auto worlds = worldMatrices(model);
    return meshCentre(model, findNode(model, "LampPanel"), worlds);
}

BrightnessChange changeBetween(const Graphics::Image& before,
                               const Graphics::Image& after)
{
    return brightnessChange(before, after, darkenThreshold);
}
} // namespace

int runCheck(const std::optional<FilePath>& file,
             const std::optional<FilePath>& saveDirectory)
{
    if (!GPU::Device::shared().isValid())
    {
        Console::print("LitScene --check: no GPU device");
        return 1;
    }

    auto view = LitSceneView {file};
    view.setBounds(
        {0.f, 0.f, static_cast<float>(checkWidth), static_cast<float>(checkHeight)});
    view.options.sampleCount = 1;

    Console::print(
        Strings::format("LitScene --check: {}, {} light(s), fly-through {:.2f} s",
                        view.sceneName,
                        view.gpuModel.lights.size(),
                        view.flyThroughDuration()));

    auto passed = true;
    auto expect = [&](bool condition, const std::string& line)
    {
        report(line, condition);
        passed = passed && condition;
    };

    expect(view.hasFlyThrough(), "the scene has an animated camera");
    expect(!view.gpuModel.lights.empty(), "the scene has lights");

    if (view.hasFlyThrough())
    {
        auto duration = view.flyThroughDuration();
        auto previous = Graphics::Image {};

        for (int quarter = 0; quarter < 4; ++quarter)
        {
            auto time = duration * 0.25f * static_cast<float>(quarter);
            view.showFlyThroughAt(time);

            auto image = renderWithShadows(view, true);
            auto spread = image.isValid() ? brightnessSpread(image) : 0.f;
            auto moved = quarter == 0 ? 1.f : changeBetween(previous, image).changed;
            saveFrame(
                image, saveDirectory, Strings::format("flythrough-t{:.1f}", time));

            expect(
                image.isValid() && spread > 0.05f && moved > 0.05f,
                Strings::format("fly-through t={:.2f}: spread {:.3f} moved {:.1f}%",
                                time,
                                spread,
                                moved * 100.f));
            previous = image;
        }

        view.showFlyThroughAt(0.f);
        auto unshadowed = renderWithShadows(view, false);
        auto shadowed = renderWithShadows(view, true);
        auto change = changeBetween(unshadowed, shadowed);
        saveFrame(unshadowed, saveDirectory, "flythrough-noshadows");

        expect(change.darkened > 0.01f && change.largestBrightening < 0.03f,
               Strings::format("shadows darken {:.1f}%, brighten at most {:.3f}",
                               change.darkened * 100.f,
                               change.largestBrightening));
    }

    showOverview(view);
    auto unshadowed = renderWithShadows(view, false);
    auto shadowed = renderWithShadows(view, true);
    saveFrame(unshadowed, saveDirectory, "overview-noshadows");
    saveFrame(shadowed, saveDirectory, "overview");

    auto original = view.gpuModel.lights;

    for (int i = 0; i < original.size(); ++i)
    {
        if (!original[i].castsShadows)
            continue;

        for (int j = 0; j < original.size(); ++j)
            view.gpuModel.lights[j].castsShadows = i == j;

        auto alone = renderWithShadows(view, true);
        auto change = changeBetween(unshadowed, alone);
        saveFrame(alone, saveDirectory, Strings::format("overview-light{}", i + 1));

        expect(view.renderer.shadowFrame().hasMaps() && change.darkened > 0.002f
                   && change.largestBrightening < 0.03f,
               Strings::format("light {} ({}) shadows {:.2f}% of the overview",
                               i + 1,
                               lightTypeName(original[i].type),
                               change.darkened * 100.f));
    }

    view.gpuModel.lights = original;

    if (auto panel = lampPanelCentre(view.model))
    {
        auto aspect = static_cast<float>(shadowed.width())
                      / static_cast<float>(shadowed.height());
        auto colour =
            pixelAt(shadowed, view.currentCamera().viewProjection(aspect), *panel);
        auto glows = brightness(colour) > 0.75f && colour.r > colour.b;
        expect(glows,
               Strings::format("emissive panel ({:.2f}, {:.2f}, {:.2f})",
                               colour.r,
                               colour.g,
                               colour.b));
    }

    Console::print(
        Strings::format("LitScene --check: {}", passed ? "PASS" : "FAIL"));
    return passed ? 0 : 1;
}
} // namespace LitSceneDemo
