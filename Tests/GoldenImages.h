#pragma once

#include <eacp/Graphics/Graphics.h>

#include <string>
#include <string_view>

namespace GoldenImages
{
using eacp::Graphics::Image;

// Errors are in 8-bit steps over red, green and blue: the drawable is opaque,
// so its alpha is not part of a golden.
struct Tolerance
{
    float meanError = 1.f;
    int maxError = 128;
    int pixelThreshold = 24;
    float overThresholdFraction = 0.005f;
};

struct Comparison
{
    bool sizesMatch = false;
    float meanError = 0.f;
    int maxError = 0;
    float overThresholdFraction = 0.f;

    bool passes(const Tolerance& tolerance) const;
    std::string describe() const;
};

Comparison
    compareImages(const Image& actual, const Image& expected, int pixelThreshold);

// The absolute difference per channel, four times brighter, opaque.
Image differenceImage(const Image& actual, const Image& expected);

// metal, d3d12, vulkan or webgpu: the goldens' subdirectory.
std::string_view backendFamily();

bool updatingGoldens();

// Goldens/<family>/<name>.png, or an invalid image when there is none.
Image loadGolden(std::string_view family, std::string_view name);

// Compares the image, made opaque, against Goldens/<backend>/<name>.png,
// writing the actual,
// expected and difference images under the build's GoldenOutput directory
// when they differ. With BLENDER_SUPPORT_UPDATE_GOLDENS=1 it writes the golden
// instead and passes.
bool matchesGolden(const Image& actual,
                   std::string_view name,
                   const Tolerance& tolerance = {});

// Writes the image, made opaque, to the build's GoldenOutput/<backend>/<name>.png
// for comparing by eye against another viewer's render.
void saveRender(const Image& image, std::string_view name);
} // namespace GoldenImages
