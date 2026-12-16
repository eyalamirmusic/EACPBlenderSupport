#pragma once

#include <BlenderSupport/Common.h>

#include <eacp/Graphics/Graphics.h>

namespace BlenderSupport::Render
{
enum class Tonemapper
{
    KhronosPbrNeutral,
    AcesHill,
    Clamp
};

Tonemapper nextTonemapper(Tonemapper tonemapper);
const char* tonemapperName(Tonemapper tonemapper);

float linearToSrgb(float linear);
float srgbToLinear(float encoded);

Vec3 khronosPbrNeutral(const Vec3& colour);
Vec3 acesHill(const Vec3& colour);
Vec3 tonemap(const Vec3& colour, Tonemapper tonemapper);

eacp::Graphics::Color toDisplay(const eacp::Graphics::Color& linear,
                                float exposure,
                                Tonemapper tonemapper);
} // namespace BlenderSupport::Render
