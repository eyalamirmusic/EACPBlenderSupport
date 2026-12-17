#include "ImageAnalysis.h"

#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>

namespace BlenderSupport::Render
{
namespace
{
bool sameSize(const Graphics::Image& a, const Graphics::Image& b)
{
    return a.isValid() && b.isValid() && a.width() == b.width()
           && a.height() == b.height();
}

float pixelCount(const Graphics::Image& image)
{
    return static_cast<float>(std::max(image.width() * image.height(), 1));
}
} // namespace

bool isNearRgb(const Graphics::Color& actual,
               const Graphics::Color& expected,
               float tolerance)
{
    return std::abs(actual.r - expected.r) <= tolerance
           && std::abs(actual.g - expected.g) <= tolerance
           && std::abs(actual.b - expected.b) <= tolerance;
}

float rgbDistance(const Graphics::Color& a, const Graphics::Color& b)
{
    return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
}

float brightness(const Graphics::Color& colour)
{
    return (colour.r + colour.g + colour.b) / 3.f;
}

bool PixelBox::empty() const
{
    return minX > maxX || minY > maxY;
}

void PixelBox::include(int x, int y)
{
    minX = std::min(minX, x);
    minY = std::min(minY, y);
    maxX = std::max(maxX, x);
    maxY = std::max(maxY, y);
}

bool PixelBox::contains(const PixelBox& other, int margin) const
{
    return other.minX >= minX - margin && other.minY >= minY - margin
           && other.maxX <= maxX + margin && other.maxY <= maxY + margin;
}

std::string PixelBox::describe() const
{
    if (empty())
        return "empty";

    return eacp::Strings::format("[{},{}..{},{}]", minX, minY, maxX, maxY);
}

Coverage measureCoverage(const Graphics::Image& image,
                         const Graphics::Color& background,
                         float tolerance)
{
    auto result = Coverage {};
    auto covered = 0;

    for (int y = 0; y < image.height(); ++y)
    {
        for (int x = 0; x < image.width(); ++x)
        {
            if (isNearRgb(image.at(x, y), background, tolerance))
                continue;

            ++covered;
            result.box.include(x, y);
        }
    }

    result.fraction = static_cast<float>(covered) / pixelCount(image);
    return result;
}

Vec2 projectToPixel(const Mat4& viewProjection,
                    const Vec3& point,
                    int width,
                    int height)
{
    auto clip = transformPoint(viewProjection, point);
    return {(clip.x * 0.5f + 0.5f) * static_cast<float>(width),
            (0.5f - clip.y * 0.5f) * static_cast<float>(height)};
}

Graphics::Color pixelAt(const Graphics::Image& image,
                        const Mat4& viewProjection,
                        const Vec3& point)
{
    auto pixel =
        projectToPixel(viewProjection, point, image.width(), image.height());
    auto x = std::clamp(static_cast<int>(pixel.x), 0, image.width() - 1);
    auto y = std::clamp(static_cast<int>(pixel.y), 0, image.height() - 1);
    return image.at(x, y);
}

PixelBox projectedBox(const Bounds& bounds,
                      const Mat4& viewProjection,
                      int width,
                      int height)
{
    auto box = PixelBox {};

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
            box.include(width - 1, height - 1);
            continue;
        }

        auto x = (clip.x / clip.w * 0.5f + 0.5f) * static_cast<float>(width);
        auto y = (0.5f - clip.y / clip.w * 0.5f) * static_cast<float>(height);
        box.include(static_cast<int>(std::floor(x)),
                    static_cast<int>(std::floor(y)));
        box.include(static_cast<int>(std::ceil(x)), static_cast<int>(std::ceil(y)));
    }

    return box;
}

float changedFraction(const Graphics::Image& a,
                      const Graphics::Image& b,
                      float tolerance)
{
    if (!sameSize(a, b))
        return 0.f;

    auto changed = 0;

    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            if (!isNearRgb(a.at(x, y), b.at(x, y), tolerance))
                ++changed;

    return static_cast<float>(changed) / pixelCount(a);
}

BrightnessChange brightnessChange(const Graphics::Image& before,
                                  const Graphics::Image& after,
                                  float threshold)
{
    auto result = BrightnessChange {};

    if (!sameSize(before, after))
        return result;

    auto darkened = 0;
    auto changed = 0;

    for (int y = 0; y < before.height(); ++y)
    {
        for (int x = 0; x < before.width(); ++x)
        {
            auto delta = brightness(after.at(x, y)) - brightness(before.at(x, y));
            darkened += delta < -threshold ? 1 : 0;
            changed += std::abs(delta) > threshold ? 1 : 0;
            result.largestBrightening = std::max(result.largestBrightening, delta);
        }
    }

    result.darkened = static_cast<float>(darkened) / pixelCount(before);
    result.changed = static_cast<float>(changed) / pixelCount(before);
    return result;
}

float brightnessSpread(const Graphics::Image& image)
{
    auto sum = 0.f;
    auto sumSquares = 0.f;
    auto count = pixelCount(image);

    for (int y = 0; y < image.height(); ++y)
    {
        for (int x = 0; x < image.width(); ++x)
        {
            auto value = brightness(image.at(x, y));
            sum += value;
            sumSquares += value * value;
        }
    }

    auto mean = sum / count;
    return std::sqrt(std::max(sumSquares / count - mean * mean, 0.f));
}
} // namespace BlenderSupport::Render
