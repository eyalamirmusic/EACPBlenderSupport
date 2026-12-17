#include "GoldenImages.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Environment.h>
#include <eacp/Core/Utils/FilePath.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace GoldenImages
{
using eacp::FilePath;
using eacp::Graphics::Color;

namespace
{
int channelError(float actual, float expected)
{
    return static_cast<int>(std::lround(std::abs(actual - expected) * 255.f));
}

int pixelError(const Color& actual, const Color& expected, int& sum)
{
    auto largest = 0;

    for (auto error: {channelError(actual.r, expected.r),
                      channelError(actual.g, expected.g),
                      channelError(actual.b, expected.b)})
    {
        sum += error;
        largest = std::max(largest, error);
    }

    return largest;
}

Image opaque(const Image& image)
{
    auto result = image;

    for (int y = 0; y < result.height(); ++y)
    {
        for (int x = 0; x < result.width(); ++x)
        {
            auto colour = result.at(x, y);
            colour.a = 1.f;
            result.set(x, y, colour);
        }
    }

    return result;
}

bool sameSize(const Image& a, const Image& b)
{
    return a.isValid() && b.isValid() && a.width() == b.width()
           && a.height() == b.height();
}

FilePath goldenPath(std::string_view family, std::string_view name)
{
    return FilePath {BLENDER_GOLDEN_DIRECTORY} / family
           / eacp::Strings::format("{}.png", name);
}

FilePath outputPath(std::string_view name, std::string_view kind)
{
    return FilePath {BLENDER_GOLDEN_OUTPUT_DIRECTORY} / backendFamily()
           / eacp::Strings::format("{}-{}.png", name, kind);
}

Image loadImage(const FilePath& path)
{
    if (!eacp::Files::exists(path))
        return {};

    auto options = eacp::Graphics::ImageDecodeOptions {};
    options.rawData = true;
    return Image::load(path, options);
}

void writeFailureImages(const Image& actual,
                        const Image& expected,
                        std::string_view name)
{
    actual.save(outputPath(name, "actual"));

    if (!expected.isValid())
        return;

    expected.save(outputPath(name, "expected"));

    if (sameSize(actual, expected))
        differenceImage(actual, expected).save(outputPath(name, "diff"));
}
} // namespace

bool Comparison::passes(const Tolerance& tolerance) const
{
    return sizesMatch && meanError <= tolerance.meanError
           && maxError <= tolerance.maxError
           && overThresholdFraction <= tolerance.overThresholdFraction;
}

std::string Comparison::describe() const
{
    if (!sizesMatch)
        return "sizes differ";

    return eacp::Strings::format("mean {:.3f}, max {}, over threshold {:.3f}%",
                                 meanError,
                                 maxError,
                                 overThresholdFraction * 100.f);
}

Comparison
    compareImages(const Image& actual, const Image& expected, int pixelThreshold)
{
    auto comparison = Comparison {};
    comparison.sizesMatch = sameSize(actual, expected);

    if (!comparison.sizesMatch)
        return comparison;

    auto sum = 0;
    auto overThreshold = 0;

    for (int y = 0; y < actual.height(); ++y)
    {
        for (int x = 0; x < actual.width(); ++x)
        {
            auto error = pixelError(actual.at(x, y), expected.at(x, y), sum);
            comparison.maxError = std::max(comparison.maxError, error);

            if (error > pixelThreshold)
                ++overThreshold;
        }
    }

    auto pixels = static_cast<float>(actual.width() * actual.height());
    comparison.meanError = static_cast<float>(sum) / (pixels * 3.f);
    comparison.overThresholdFraction = static_cast<float>(overThreshold) / pixels;
    return comparison;
}

Image differenceImage(const Image& actual, const Image& expected)
{
    auto difference = Image {actual.width(), actual.height()};

    for (int y = 0; y < actual.height(); ++y)
    {
        for (int x = 0; x < actual.width(); ++x)
        {
            auto a = actual.at(x, y);
            auto e = expected.at(x, y);
            auto scaled = [](float value) { return std::min(value * 4.f, 1.f); };
            difference.set(x,
                           y,
                           Color {scaled(std::abs(a.r - e.r)),
                                  scaled(std::abs(a.g - e.g)),
                                  scaled(std::abs(a.b - e.b)),
                                  1.f});
        }
    }

    return difference;
}

std::string_view backendFamily()
{
#if defined(__EMSCRIPTEN__)
    return "webgpu";
#elif defined(__APPLE__)
    return "metal";
#elif defined(_WIN32)
    return "d3d12";
#else
    return "vulkan";
#endif
}

bool updatingGoldens()
{
    return eacp::getEnvFlag("BLENDER_SUPPORT_UPDATE_GOLDENS");
}

Image loadGolden(std::string_view family, std::string_view name)
{
    return loadImage(goldenPath(family, name));
}

bool matchesGolden(const Image& rendered,
                   std::string_view name,
                   const Tolerance& tolerance)
{
    auto path = goldenPath(backendFamily(), name);
    auto actual = opaque(rendered);

    if (updatingGoldens())
    {
        actual.save(path);
        eacp::Console::print(
            eacp::Strings::format("Golden {}: wrote {}", name, path.str()));
        return true;
    }

    auto expected = loadImage(path);

    if (!expected.isValid())
    {
        writeFailureImages(actual, expected, name);
        eacp::Console::print(eacp::Strings::format(
            "Golden {}: no golden at {}; run with BLENDER_SUPPORT_UPDATE_GOLDENS=1",
            name,
            path.str()));
        return false;
    }

    auto comparison = compareImages(actual, expected, tolerance.pixelThreshold);
    auto passed = comparison.passes(tolerance);

    eacp::Console::print(eacp::Strings::format("Golden {} ({}): {} [{}]",
                                               name,
                                               backendFamily(),
                                               comparison.describe(),
                                               passed ? "PASS" : "FAIL"));

    if (!passed)
    {
        writeFailureImages(actual, expected, name);
        eacp::Console::print(eacp::Strings::format(
            "Golden {}: images written to {}",
            name,
            outputPath(name, "actual").parentDirectory().str()));
    }

    return passed;
}

void saveRender(const Image& image, std::string_view name)
{
    auto path = FilePath {BLENDER_GOLDEN_OUTPUT_DIRECTORY} / backendFamily()
                / eacp::Strings::format("{}.png", name);
    eacp::Files::createDirectories(path.parentDirectory());
    opaque(image).save(path);
}
} // namespace GoldenImages
