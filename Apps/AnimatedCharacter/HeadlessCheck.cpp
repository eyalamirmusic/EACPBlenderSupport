#include "HeadlessCheck.h"

#include "CharacterView.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <climits>
#include <cmath>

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

struct PixelBox
{
    int minX = INT_MAX;
    int minY = INT_MAX;
    int maxX = INT_MIN;
    int maxY = INT_MIN;

    bool empty() const { return minX > maxX || minY > maxY; }

    void include(int x, int y)
    {
        minX = std::min(minX, x);
        minY = std::min(minY, y);
        maxX = std::max(maxX, x);
        maxY = std::max(maxY, y);
    }

    bool contains(const PixelBox& other, int margin) const
    {
        return other.minX >= minX - margin && other.minY >= minY - margin
               && other.maxX <= maxX + margin && other.maxY <= maxY + margin;
    }

    std::string describe() const
    {
        if (empty())
            return "empty";

        return Strings::format("[{},{}..{},{}]", minX, minY, maxX, maxY);
    }
};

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

bool isNearColor(const Graphics::Color& actual,
                 const Graphics::Color& expected,
                 float tolerance)
{
    return std::abs(actual.r - expected.r) <= tolerance
           && std::abs(actual.g - expected.g) <= tolerance
           && std::abs(actual.b - expected.b) <= tolerance;
}

PixelBox projectedBox(const Bounds& bounds, const Mat4& viewProjection, int size)
{
    auto box = PixelBox {};
    auto extent = static_cast<float>(size);

    for (int corner = 0; corner < 8; ++corner)
    {
        auto point = Vec4 {corner & 1 ? bounds.maximum.x : bounds.minimum.x,
                           corner & 2 ? bounds.maximum.y : bounds.minimum.y,
                           corner & 4 ? bounds.maximum.z : bounds.minimum.z,
                           1.f};
        auto clip = viewProjection * point;

        if (clip.w <= 1e-4f)
        {
            box.include(0, 0);
            box.include(size - 1, size - 1);
            continue;
        }

        auto x = (clip.x / clip.w * 0.5f + 0.5f) * extent;
        auto y = (0.5f - clip.y / clip.w * 0.5f) * extent;
        box.include(static_cast<int>(std::floor(x)),
                    static_cast<int>(std::floor(y)));
        box.include(static_cast<int>(std::ceil(x)), static_cast<int>(std::ceil(y)));
    }

    return box;
}

float changedFraction(const Graphics::Image& a, const Graphics::Image& b)
{
    if (!a.isValid() || !b.isValid() || a.width() != b.width()
        || a.height() != b.height())
        return 0.f;

    auto changed = 0;

    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            if (!isNearColor(a.at(x, y), b.at(x, y), changeThreshold))
                ++changed;

    return static_cast<float>(changed) / static_cast<float>(a.width() * a.height());
}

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
    auto lit = 0;

    for (int y = 0; y < result.image.height(); ++y)
    {
        for (int x = 0; x < result.image.width(); ++x)
        {
            if (isNearColor(result.image.at(x, y), background, backgroundTolerance))
                continue;

            ++lit;
            result.lit.include(x, y);
        }
    }

    auto total = std::max(result.image.width() * result.image.height(), 1);
    result.coverage = static_cast<float>(lit) / static_cast<float>(total);
    result.cornerClear =
        isNearColor(result.image.at(1, 1), background, backgroundTolerance);
    result.expected = projectedBox(
        expectedBounds, view.camera.viewProjectionMatrix(1.f), imageSize);
    return result;
}

Bounds currentBounds(const CharacterView& view)
{
    if (view.clipCount() == 0)
        return posedBounds(view.model, restPose(view.model));

    return posedBounds(view.model, view.player->evaluate(view.model));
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

    auto stem = fileStem(view.modelName);
    auto clip = view.player->getClip();
    auto clipLabel = Strings::format("clip{}", clip + 1);
    auto duration = view.player->getClipDuration(clip);
    Console::print(Strings::format(
        "AnimatedCharacter --check: {} clip '{}' {:.2f} s, {} joint(s), {} clip(s)",
        view.modelName,
        view.clipName(clip),
        duration,
        jointPositions(view.model, view.pose.nodeWorlds()).size(),
        view.clipCount()));

    view.showPoseAt(clip, 0.f);
    view.frameCamera();
    view.camera.yaw = 0.6f;
    view.camera.pitch = 0.15f;

    auto passed = true;
    auto largestChange = 0.f;

    auto restModelPose = restPose(view.model);
    view.pose.update(view.model, restModelPose);
    auto rest = measureFrame(view, "rest", posedBounds(view.model, restModelPose));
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
                                  currentBounds(view));
        auto change = changedFraction(rest.image, frame.image);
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
        view.player->crossfadeTo(nextClip, 1.f);
        view.player->update(0.5f);
        view.player->pause();
        view.refreshPose();

        auto frame =
            measureFrame(view,
                         Strings::format("crossfade-{}-{}", clip + 1, nextClip + 1),
                         currentBounds(view));
        auto change = changedFraction(midClip.image, frame.image);
        printFrame(frame, change);
        saveFrame(frame.image, saveDirectory, stem, frame.label);
        passed = passed && frame.passes() && view.player->isCrossfading();
    }

    if (!view.model.skins.empty())
    {
        view.showPoseAt(clip, duration * 0.5f);
        view.showSkeleton = true;
        auto overlaid = view.renderToImage(1.f);
        view.showSkeleton = false;

        auto overlayChange = changedFraction(midClip.image, overlaid);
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
