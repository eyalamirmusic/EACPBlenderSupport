#pragma once

#include <BlenderSupport/Maths/Bounds.h>
#include <eacp/Graphics/Graphics.h>

#include <climits>
#include <string>

namespace BlenderSupport::Render
{
namespace Graphics = eacp::Graphics;

// Checks on rendered frames, for headless self-tests and visual regression:
// how much of a picture is not the background, where a world point or box
// lands in it, and how two pictures differ. Colours compare on red, green and
// blue only, as they are in the image (display-encoded for a rendered frame).

bool isNearRgb(const Graphics::Color& actual,
               const Graphics::Color& expected,
               float tolerance);

// |dr| + |dg| + |db|.
float rgbDistance(const Graphics::Color& a, const Graphics::Color& b);

// The mean of red, green and blue.
float brightness(const Graphics::Color& colour);

// Both valid and of the same width and height.
bool sameSize(const Graphics::Image& a, const Graphics::Image& b);

// An inclusive box of pixels, rows counted from the top.
struct PixelBox
{
    int minX = INT_MAX;
    int minY = INT_MAX;
    int maxX = INT_MIN;
    int maxY = INT_MIN;

    bool empty() const;
    void include(int x, int y);
    bool contains(const PixelBox& other, int margin = 0) const;

    // "[minX,minY..maxX,maxY]" or "empty".
    std::string describe() const;
};

// The pixels further than `tolerance` from the background: their share of the
// image and the box around them.
struct Coverage
{
    float fraction = 0.f;
    PixelBox box;
};

Coverage measureCoverage(const Graphics::Image& image,
                         const Graphics::Color& background,
                         float tolerance = 0.03f);

// Where a world point lands in a width x height image through a camera's
// view-projection, in pixels from the top left, unrounded.
Vec2 projectToPixel(const Mat4& viewProjection,
                    const Vec3& point,
                    int width,
                    int height);

// The pixel a world point lands on, clamped to the image.
Graphics::Color pixelAt(const Graphics::Image& image,
                        const Mat4& viewProjection,
                        const Vec3& point);

// The pixel box the bounds' eight corners project into. A corner behind the
// camera makes it the whole image.
PixelBox projectedBox(const Bounds& bounds,
                      const Mat4& viewProjection,
                      int width,
                      int height);

// The share of pixels whose colour moved by more than `tolerance`; 0 when
// the images differ in size or either is invalid.
float changedFraction(const Graphics::Image& a,
                      const Graphics::Image& b,
                      float tolerance);

// How brightness moved from one image to another: the share of pixels that
// darkened, and that changed either way, by more than the threshold, and the
// most any pixel brightened. Zeros when the images differ in size or either
// is invalid.
struct BrightnessChange
{
    float darkened = 0.f;
    float changed = 0.f;
    float largestBrightening = 0.f;
};

BrightnessChange brightnessChange(const Graphics::Image& before,
                                  const Graphics::Image& after,
                                  float threshold);

// The standard deviation of the pixels' brightness: near 0 for a flat image.
float brightnessSpread(const Graphics::Image& image);
} // namespace BlenderSupport::Render
