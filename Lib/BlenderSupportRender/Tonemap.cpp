#include "Tonemap.h"

#include <algorithm>
#include <cmath>

namespace BlenderSupport::Render
{
namespace
{
float clampUnit(float value)
{
    return std::clamp(value, 0.f, 1.f);
}

Vec3 clampUnit(const Vec3& value)
{
    return {clampUnit(value.x), clampUnit(value.y), clampUnit(value.z)};
}

Vec3 rrtAndOdtFit(const Vec3& colour)
{
    auto fit = [](float v)
    {
        auto a = v * (v + 0.0245786f) - 0.000090537f;
        auto b = v * (0.983729f * v + 0.4329510f) + 0.238081f;
        return a / b;
    };

    return {fit(colour.x), fit(colour.y), fit(colour.z)};
}
} // namespace

Tonemapper nextTonemapper(Tonemapper tonemapper)
{
    switch (tonemapper)
    {
        case Tonemapper::KhronosPbrNeutral:
            return Tonemapper::AcesHill;
        case Tonemapper::AcesHill:
            return Tonemapper::Clamp;
        case Tonemapper::Clamp:
            break;
    }

    return Tonemapper::KhronosPbrNeutral;
}

const char* tonemapperName(Tonemapper tonemapper)
{
    switch (tonemapper)
    {
        case Tonemapper::KhronosPbrNeutral:
            return "Khronos PBR Neutral";
        case Tonemapper::AcesHill:
            return "ACES (Hill fit)";
        case Tonemapper::Clamp:
            break;
    }

    return "Clamp";
}

float linearToSrgb(float linear)
{
    auto value = clampUnit(linear);

    if (value <= 0.0031308f)
        return value * 12.92f;

    return 1.055f * std::pow(value, 1.f / 2.4f) - 0.055f;
}

float srgbToLinear(float encoded)
{
    auto value = clampUnit(encoded);

    if (value <= 0.04045f)
        return value / 12.92f;

    return std::pow((value + 0.055f) / 1.055f, 2.4f);
}

Vec3 khronosPbrNeutral(const Vec3& colour)
{
    constexpr auto startCompression = 0.8f - 0.04f;
    constexpr auto desaturation = 0.15f;
    constexpr auto d = 1.f - startCompression;

    auto x = std::min(colour.x, std::min(colour.y, colour.z));
    auto offset = x < 0.08f ? x - 6.25f * x * x : 0.04f;
    auto result = colour - Vec3 {offset, offset, offset};

    auto peak = std::max(result.x, std::max(result.y, result.z));

    if (peak < startCompression)
        return result;

    auto newPeak = 1.f - d * d / (peak + d - startCompression);
    result *= newPeak / peak;

    auto g = 1.f - 1.f / (desaturation * (peak - newPeak) + 1.f);
    return eacp::Maths::lerp(result, Vec3 {newPeak, newPeak, newPeak}, g);
}

Vec3 acesHill(const Vec3& colour)
{
    auto input = Vec3 {
        dot(Vec3 {0.59719f, 0.35458f, 0.04823f}, colour),
        dot(Vec3 {0.07600f, 0.90834f, 0.01566f}, colour),
        dot(Vec3 {0.02840f, 0.13383f, 0.83777f}, colour),
    };

    auto fitted = rrtAndOdtFit(input);

    auto output = Vec3 {
        dot(Vec3 {1.60475f, -0.53108f, -0.07367f}, fitted),
        dot(Vec3 {-0.10208f, 1.10813f, -0.00605f}, fitted),
        dot(Vec3 {-0.00327f, -0.07276f, 1.07602f}, fitted),
    };

    return clampUnit(output);
}

Vec3 tonemap(const Vec3& colour, Tonemapper tonemapper)
{
    auto positive = max(colour, Vec3 {});

    switch (tonemapper)
    {
        case Tonemapper::KhronosPbrNeutral:
            return clampUnit(khronosPbrNeutral(positive));
        case Tonemapper::AcesHill:
            return acesHill(positive);
        case Tonemapper::Clamp:
            break;
    }

    return clampUnit(positive);
}

eacp::Graphics::Color toDisplay(const eacp::Graphics::Color& linear,
                                float exposure,
                                Tonemapper tonemapper)
{
    auto exposed = Vec3 {linear.r, linear.g, linear.b} * exposure;
    auto mapped = tonemap(exposed, tonemapper);

    return {
        linearToSrgb(mapped.x), linearToSrgb(mapped.y), linearToSrgb(mapped.z), 1.f};
}
} // namespace BlenderSupport::Render
