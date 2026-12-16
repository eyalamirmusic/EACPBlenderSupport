#include "HeadlessCheck.h"

#include "LitSceneView.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>

namespace LitSceneDemo
{
namespace
{
constexpr auto checkWidth = 320;
constexpr auto checkHeight = 240;
constexpr auto darkenThreshold = 0.03f;

float brightnessOf(const Graphics::Color& colour)
{
    return (colour.r + colour.g + colour.b) / 3.f;
}

float brightnessSpread(const Graphics::Image& image)
{
    auto sum = 0.f;
    auto sumSquares = 0.f;
    auto count = static_cast<float>(std::max(image.width() * image.height(), 1));

    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
        {
            auto value = brightnessOf(image.at(x, y));
            sum += value;
            sumSquares += value * value;
        }

    auto mean = sum / count;
    return std::sqrt(std::max(sumSquares / count - mean * mean, 0.f));
}

struct Change
{
    float darkened = 0.f;
    float changed = 0.f;
    float largestBrightening = 0.f;
};

Change changeBetween(const Graphics::Image& before, const Graphics::Image& after)
{
    auto result = Change {};

    if (!before.isValid() || !after.isValid() || before.width() != after.width()
        || before.height() != after.height())
        return result;

    auto darkened = 0;
    auto changed = 0;

    for (int y = 0; y < before.height(); ++y)
        for (int x = 0; x < before.width(); ++x)
        {
            auto delta =
                brightnessOf(after.at(x, y)) - brightnessOf(before.at(x, y));
            darkened += delta < -darkenThreshold ? 1 : 0;
            changed += std::abs(delta) > darkenThreshold ? 1 : 0;
            result.largestBrightening = std::max(result.largestBrightening, delta);
        }

    auto total = static_cast<float>(before.width() * before.height());
    result.darkened = static_cast<float>(darkened) / total;
    result.changed = static_cast<float>(changed) / total;
    return result;
}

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
    view.flyingThrough = false;
    view.orbit.frame(view.gpuModel.bounds);
    view.orbit.yaw = 0.35f;
    view.orbit.pitch = 0.45f;
    view.orbit.distance *= 0.8f;
}

// The centre of the first node named "LampPanel", the room's emissive panel.
std::optional<Vec3> lampPanelCentre(const Model& model)
{
    auto worlds = worldMatrices(model);

    for (int i = 0; i < model.nodes.size(); ++i)
    {
        const auto& node = model.nodes[i];

        if (node.name == "LampPanel" && node.meshIndex >= 0
            && node.meshIndex < model.meshes.size())
            return transformPoint(worlds[i],
                                  model.meshes[node.meshIndex].bounds.centre());
    }

    return std::nullopt;
}

Graphics::Color pixelAt(const Graphics::Image& image,
                        const SceneCamera& camera,
                        const Vec3& point)
{
    auto width = static_cast<float>(image.width());
    auto height = static_cast<float>(image.height());
    auto clip = transformPoint(camera.viewProjection(width / height), point);
    auto x = std::clamp(
        static_cast<int>((clip.x * 0.5f + 0.5f) * width), 0, image.width() - 1);
    auto y = std::clamp(
        static_cast<int>((0.5f - clip.y * 0.5f) * height), 0, image.height() - 1);
    return image.at(x, y);
}

const char* kindName(LightType type)
{
    switch (type)
    {
        case LightType::Directional:
            return "directional";
        case LightType::Point:
            return "point";
        case LightType::Spot:
            return "spot";
    }

    return "light";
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
                               kindName(original[i].type),
                               change.darkened * 100.f));
    }

    view.gpuModel.lights = original;

    if (auto panel = lampPanelCentre(view.model))
    {
        auto colour = pixelAt(shadowed, view.currentCamera(), *panel);
        auto glows = brightnessOf(colour) > 0.75f && colour.r > colour.b;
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
