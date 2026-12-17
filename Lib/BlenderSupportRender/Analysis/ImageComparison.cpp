#include "ImageComparison.h"
#include "ImageAnalysis.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Environment.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Core/Utils/Strings.h>
#include <eacp/GPU/GPU.h>

#include <algorithm>
#include <cmath>
#include <exception>

namespace BlenderSupport::Render
{
namespace Strings = eacp::Strings;
namespace GPU = eacp::GPU;
using Graphics::Color;
using Graphics::Image;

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

FilePath
    outputPath(const FilePath& output, std::string_view name, std::string_view kind)
{
    return output / backendFamily() / Strings::format("{}-{}.png", name, kind);
}

// Images kept only to look at: a suite run from adb shell has no Java VM for
// Android's image codec, and its checks stand without them.
void saveForInspection(const Image& image, const FilePath& path)
{
    try
    {
        image.save(path);
    }
    catch (const std::exception& error)
    {
        eacp::Console::print(
            Strings::format("{} not saved: {}", path.fileName(), error.what()));
    }
}

void writeFailureImages(const FilePath& output,
                        const Image& actual,
                        const Image& expected,
                        std::string_view name)
{
    saveForInspection(actual, outputPath(output, name, "actual"));

    if (!expected.isValid())
        return;

    saveForInspection(expected, outputPath(output, name, "expected"));

    if (sameSize(actual, expected))
        saveForInspection(differenceImage(actual, expected),
                          outputPath(output, name, "diff"));
}
} // namespace

bool ImageComparison::passes(const ImageTolerance& tolerance) const
{
    return sizesMatch && meanError <= tolerance.meanError
           && maxError <= tolerance.maxError
           && overThresholdFraction <= tolerance.overThresholdFraction;
}

std::string ImageComparison::describe() const
{
    if (!sizesMatch)
        return "sizes differ";

    return Strings::format("mean {:.3f}, max {}, over threshold {:.3f}%",
                           meanError,
                           maxError,
                           overThresholdFraction * 100.f);
}

ImageComparison
    compareImages(const Image& actual, const Image& expected, int pixelThreshold)
{
    auto comparison = ImageComparison {};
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
    auto scaled = [](float value) { return std::min(value * 4.f, 1.f); };

    for (int y = 0; y < actual.height(); ++y)
    {
        for (int x = 0; x < actual.width(); ++x)
        {
            auto a = actual.at(x, y);
            auto e = expected.at(x, y);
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

Image opaqueCopy(const Image& image)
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

Image loadRawImage(const FilePath& path)
{
    if (!eacp::Files::exists(path))
        return {};

    auto options = Graphics::ImageDecodeOptions {};
    options.rawData = true;
    return Image::load(path, options);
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

bool isSoftwareRasteriser(std::string_view deviceName)
{
    auto name = Strings::toLower(deviceName);

    for (auto rasteriser:
         {"llvmpipe", "lavapipe", "swiftshader", "microsoft basic render driver"})
    {
        if (Strings::contains(name, rasteriser))
            return true;
    }

    return false;
}

bool drawsOnSoftwareRasteriser()
{
    static const auto software = isSoftwareRasteriser(GPU::Device::shared().name());
    return software;
}

ImageTolerance toleranceOnThisDevice(const ImageTolerance& tolerance)
{
    if (!drawsOnSoftwareRasteriser())
        return tolerance;

    auto relaxed = tolerance;
    relaxed.maxError = 255;
    relaxed.overThresholdFraction = std::max(tolerance.overThresholdFraction, 0.01f);
    return relaxed;
}

bool updatingGoldens()
{
    return eacp::getEnvFlag("BLENDER_SUPPORT_UPDATE_GOLDENS");
}

FilePath GoldenStore::goldenPath(std::string_view family,
                                 std::string_view name) const
{
    return goldens / family / Strings::format("{}.png", name);
}

Image GoldenStore::load(std::string_view family, std::string_view name) const
{
    return loadRawImage(goldenPath(family, name));
}

bool GoldenStore::matches(const Image& rendered,
                          std::string_view name,
                          const ImageTolerance& tolerance) const
{
    auto path = goldenPath(backendFamily(), name);
    auto actual = opaqueCopy(rendered);

    if (updatingGoldens())
    {
        actual.save(path);
        eacp::Console::print(
            Strings::format("Golden {}: wrote {}", name, path.str()));
        return true;
    }

    auto expected = loadRawImage(path);

    if (!expected.isValid())
    {
        writeFailureImages(output, actual, expected, name);
        eacp::Console::print(Strings::format(
            "Golden {}: no golden at {}; run with BLENDER_SUPPORT_UPDATE_GOLDENS=1",
            name,
            path.str()));
        return false;
    }

    auto comparison = compareImages(actual, expected, tolerance.pixelThreshold);
    auto passed = comparison.passes(toleranceOnThisDevice(tolerance));

    eacp::Console::print(
        Strings::format("Golden {} ({}{}): {} [{}]",
                        name,
                        backendFamily(),
                        drawsOnSoftwareRasteriser() ? ", software rasteriser" : "",
                        comparison.describe(),
                        passed ? "PASS" : "FAIL"));

    if (!passed)
    {
        writeFailureImages(output, actual, expected, name);
        eacp::Console::print(Strings::format(
            "Golden {}: images written to {}",
            name,
            outputPath(output, name, "actual").parentDirectory().str()));
    }

    return passed;
}

void GoldenStore::saveRender(const Image& image, std::string_view name) const
{
    auto path = output / backendFamily() / Strings::format("{}.png", name);
    eacp::Files::createDirectories(path.parentDirectory());
    saveForInspection(opaqueCopy(image), path);
}
} // namespace BlenderSupport::Render
