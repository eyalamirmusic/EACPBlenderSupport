#pragma once

#include <BlenderSupport/Common.h>
#include <eacp/Graphics/Graphics.h>

#include <string>
#include <string_view>

namespace BlenderSupport::Render
{
namespace Graphics = eacp::Graphics;

// Golden-image comparison: errors are in 8-bit steps over red, green and
// blue, since a drawable is opaque and its alpha is no part of the picture.
struct ImageTolerance
{
    float meanError = 1.f;
    int maxError = 128;
    int pixelThreshold = 24;
    float overThresholdFraction = 0.005f;
};

struct ImageComparison
{
    bool sizesMatch = false;
    float meanError = 0.f;
    int maxError = 0;
    float overThresholdFraction = 0.f;

    bool passes(const ImageTolerance& tolerance) const;
    std::string describe() const;
};

ImageComparison compareImages(const Graphics::Image& actual,
                              const Graphics::Image& expected,
                              int pixelThreshold);

// The absolute difference per channel, four times brighter, opaque.
Graphics::Image differenceImage(const Graphics::Image& actual,
                                const Graphics::Image& expected);

Graphics::Image opaqueCopy(const Graphics::Image& image);

// A PNG's pixels exactly as stored, with no colour management; invalid when
// the file is missing.
Graphics::Image loadRawImage(const FilePath& path);

// metal, d3d12, vulkan or webgpu: the GPU backend this build draws with, and
// the folder its goldens live in.
std::string_view backendFamily();

// Whether a GPU of this name is a CPU rasteriser: Mesa's llvmpipe (lavapipe),
// D3D12's WARP (the Microsoft Basic Render Driver) or Chrome's SwiftShader.
bool isSoftwareRasteriser(std::string_view deviceName);

// Whether GPU::Device::shared() is one.
bool drawsOnSoftwareRasteriser();

// The tolerance to compare this device's render with a golden drawn on a
// hardware GPU. A software rasteriser lands a few isolated pixels of a thin
// highlight or a texel edge far from where a GPU does, so there no single
// pixel's error is limited and a few more pixels may pass the threshold; the
// mean is held as it is.
ImageTolerance toleranceOnThisDevice(const ImageTolerance& tolerance = {});

// BLENDER_SUPPORT_UPDATE_GOLDENS is set: matches() writes goldens.
bool updatingGoldens();

// Goldens kept as <goldens>/<family>/<name>.png, failures written to
// <output>/<family>/<name>-{actual,expected,diff}.png.
struct GoldenStore
{
    FilePath goldens;
    FilePath output;

    FilePath goldenPath(std::string_view family, std::string_view name) const;

    // Invalid when there is none.
    Graphics::Image load(std::string_view family, std::string_view name) const;

    // Compares the image, made opaque, with this backend's golden by
    // toleranceOnThisDevice(tolerance), printing the result and writing the
    // images when they differ. With
    // updatingGoldens() it writes the golden instead and passes.
    bool matches(const Graphics::Image& actual,
                 std::string_view name,
                 const ImageTolerance& tolerance = {}) const;

    // Writes the image, made opaque, to <output>/<family>/<name>.png, for
    // comparing by eye against another viewer's render.
    void saveRender(const Graphics::Image& image, std::string_view name) const;
};
} // namespace BlenderSupport::Render
