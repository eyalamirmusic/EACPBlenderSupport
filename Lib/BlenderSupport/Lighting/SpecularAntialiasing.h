#pragma once

#include "../Common.h"

namespace BlenderSupport
{
// Geometric specular antialiasing (Tokuyoshi and Kaplanyan, "Improved
// Geometric Specular Antialiasing", 2019; the form Filament ships): a
// highlight on a curved surface narrower than a pixel sparkles from frame to
// frame, which MSAA does not touch, since it shades once per pixel. The
// normal's change across the pixel (its screen-space derivatives) is taken as
// a variance and added to the GGX alpha squared, widening the lobe just
// enough for the pixel to hold it.
//
// variance scales the derivatives' squared length (the pixel filter's width);
// threshold caps what is added to alpha squared. variance 0 turns it off.
struct SpecularAntialiasing
{
    float variance = 0.15f;
    float threshold = 0.2f;

    bool isOn() const { return variance > 0.f && threshold > 0.f; }

    static SpecularAntialiasing off() { return {0.f, 0.f}; }
};

// What antialiasing adds to the GGX alpha squared for a normal changing by
// these screen-space derivatives (per pixel along x and y).
float specularKernelRoughness(const Vec3& normalDerivativeX,
                              const Vec3& normalDerivativeY,
                              const SpecularAntialiasing& settings);

// glTF's perceptual roughness, widened for a normal changing by these
// derivatives: sqrt(sqrt(min(alpha^2 + kernel, 1))), never below the
// roughness given.
float antialiasedRoughness(float perceptualRoughness,
                           const Vec3& normalDerivativeX,
                           const Vec3& normalDerivativeY,
                           const SpecularAntialiasing& settings);
} // namespace BlenderSupport
