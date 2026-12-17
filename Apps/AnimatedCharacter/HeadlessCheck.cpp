#include "HeadlessCheck.h"

#include "CharacterView.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>

namespace AnimatedCharacterDemo
{
namespace
{
constexpr auto imageSize = 256;
constexpr auto backgroundTolerance = 0.03f;
constexpr auto changeThreshold = 0.1f;
constexpr auto boundsMarginPixels = 3;
constexpr auto minimumCoverage = 0.01f;
constexpr auto minimumAnimatedChange = 0.002f;

struct FrameResult
{
    std::string label;
    Graphics::Image image;
    float coverage = 0.f;
    PixelBox lit;
    PixelBox expected;
    bool cornerClear = false;

    bool insideExpected() const
    {
        return !lit.empty() && expected.contains(lit, boundsMarginPixels);
    }

    bool passes() const
    {
        return image.isValid() && cornerClear && coverage >= minimumCoverage
               && insideExpected();
    }
};

FrameResult measureFrame(CharacterView& view,
                         const std::string& label,
                         const Bounds& expectedBounds)
{
    auto result = FrameResult {};
    result.label = label;
    result.image = view.renderToImage(1.f);

    if (!result.image.isValid())
        return result;

    auto background = displayedBackground(view.options);
    auto coverage = measureCoverage(result.image, background, backgroundTolerance);
    result.coverage = coverage.fraction;
    result.lit = coverage.box;
    result.cornerClear =
        isNearRgb(result.image.at(1, 1), background, backgroundTolerance);
    result.expected = projectedBox(
        expectedBounds, view.camera.viewProjectionMatrix(1.f), imageSize, imageSize);
    return result;
}

void printFrame(const FrameResult& frame, float changeFromRest)
{
    Console::print(Strings::format(
        "  {:<18} lit={:5.1f}% box={} expected={} changed={:5.2f}% [{}]",
        frame.label,
        frame.coverage * 100.f,
        frame.lit.describe(),
        frame.expected.describe(),
        changeFromRest * 100.f,
        frame.passes() ? "PASS" : "FAIL"));
}

void saveFrame(const Graphics::Image& image,
               const std::optional<FilePath>& directory,
               const std::string& stem,
               const std::string& label)
{
    if (!directory || !image.isValid())
        return;

    Files::createDirectories(*directory);
    image.save(*directory / Strings::format("{}-{}.png", stem, label));
}

std::string fileStem(const std::string& name)
{
    auto dot = name.find_last_of('.');
    auto stem = dot == std::string::npos ? name : name.substr(0, dot);
    std::replace(stem.begin(), stem.end(), ' ', '_');
    return stem;
}
} // namespace

int runCheck(const std::optional<FilePath>& file,
             const std::optional<FilePath>& saveDirectory,
             int startClip)
{
    if (!GPU::Device::shared().isValid())
    {
        Console::print("AnimatedCharacter --check: no GPU device");
        return 1;
    }

    auto view = CharacterView {file, startClip};
    view.options.showSky = false;
    view.showSkeleton = false;
    view.setBounds(
        {0.f, 0.f, static_cast<float>(imageSize), static_cast<float>(imageSize)});

    if (view.clipCount() == 0)
    {
        Console::print(
            Strings::format("AnimatedCharacter --check: {} has no animations [FAIL]",
                            view.modelName));
        return 1;
    }

    auto& player = view.player();
    auto stem = fileStem(view.modelName);
    auto clip = player.getClip();
    auto clipLabel = Strings::format("clip{}", clip + 1);
    auto duration = player.getClipDuration(clip);
    Console::print(Strings::format(
        "AnimatedCharacter --check: {} clip '{}' {:.2f} s, {} joint(s), {} clip(s)",
        view.modelName,
        view.clipName(clip),
        duration,
        jointPositions(view.model(), view.character.nodeWorlds()).size(),
        view.clipCount()));

    view.showPoseAt(clip, 0.f);
    view.frameCamera();
    view.camera.yaw = 0.6f;
    view.camera.pitch = 0.15f;

    auto passed = true;
    auto largestChange = 0.f;

    auto restModelPose = restPose(view.model());
    view.character.showPose(restModelPose);
    auto rest = measureFrame(view, "rest", posedBounds(view.model(), restModelPose));
    printFrame(rest, 0.f);
    saveFrame(rest.image, saveDirectory, stem, rest.label);
    passed = passed && rest.passes();

    auto midClip = FrameResult {};

    for (int quarter = 1; quarter <= 3; ++quarter)
    {
        auto time = duration * 0.25f * static_cast<float>(quarter);
        view.showPoseAt(clip, time);

        auto frame = measureFrame(view,
                                  Strings::format("{}-t{:.2f}", clipLabel, time),
                                  view.character.currentBounds());
        auto change = changedFraction(rest.image, frame.image, changeThreshold);
        largestChange = std::max(largestChange, change);
        printFrame(frame, change);
        saveFrame(frame.image, saveDirectory, stem, frame.label);
        passed = passed && frame.passes();

        if (quarter == 2)
            midClip = std::move(frame);
    }

    if (view.clipCount() > 1)
    {
        auto nextClip = (clip + 1) % view.clipCount();
        view.showPoseAt(clip, duration * 0.5f);
        player.crossfadeTo(nextClip, 1.f);
        player.update(0.5f);
        player.pause();
        view.character.refreshPose();

        auto frame =
            measureFrame(view,
                         Strings::format("crossfade-{}-{}", clip + 1, nextClip + 1),
                         view.character.currentBounds());
        auto change = changedFraction(midClip.image, frame.image, changeThreshold);
        printFrame(frame, change);
        saveFrame(frame.image, saveDirectory, stem, frame.label);
        passed = passed && frame.passes() && player.isCrossfading();
    }

    if (!view.model().skins.empty())
    {
        view.showPoseAt(clip, duration * 0.5f);
        view.showSkeleton = true;
        auto overlaid = view.renderToImage(1.f);
        view.showSkeleton = false;

        auto overlayChange =
            changedFraction(midClip.image, overlaid, changeThreshold);
        auto drawn = overlayChange > 0.f;
        Console::print(Strings::format("  skeleton overlay   changed={:5.2f}% [{}]",
                                       overlayChange * 100.f,
                                       drawn ? "PASS" : "FAIL"));
        saveFrame(overlaid, saveDirectory, stem, "skeleton");
        passed = passed && drawn;
    }

    auto animates = largestChange >= minimumAnimatedChange;
    Console::print(Strings::format(
        "AnimatedCharacter --check: largest change from rest {:.2f}% [{}]",
        largestChange * 100.f,
        animates ? "PASS" : "FAIL"));

    passed = passed && animates;
    Console::print(
        Strings::format("AnimatedCharacter --check: {}", passed ? "PASS" : "FAIL"));
    return passed ? 0 : 1;
}
} // namespace AnimatedCharacterDemo
