#pragma once

#include "HdrImage.h"

namespace BlenderSupport
{
constexpr auto shCoefficientCount = 9;

// Order-2 real spherical harmonics, in the order
//   Y00, Y1-1 (y), Y10 (z), Y11 (x), Y2-2 (xy), Y2-1 (yz), Y20 (3z^2 - 1),
//   Y21 (xz), Y22 (x^2 - y^2)
// over the world's own x, y, z (glTF: Y up).
Array<float, shCoefficientCount> shBasis(const Vec3& unitDirection);

// Radiance projected onto the nine basis functions, one RGB triple each.
struct RadianceSH
{
    Array<Vec3, shCoefficientCount> coefficients {};

    Vec3 evaluate(const Vec3& direction) const;
};

// Ready for a shader: the cosine-lobe convolution, the basis constants and the
// Lambert 1/pi folded into each coefficient, so diffuse light for an albedo of
// one is
//   c0 + c1 y + c2 z + c3 x + c4 xy + c5 yz + c6 (3z^2 - 1) + c7 xz
//      + c8 (x^2 - y^2)
// at the unit normal (x, y, z). Each Vec4 is (r, g, b, 0). A constant
// environment of radiance L is c0 = L and the rest zero.
struct IrradianceSH
{
    Array<Vec4, shCoefficientCount> coefficients {};

    static IrradianceSH fromRadiance(const RadianceSH& radiance);
    static IrradianceSH constant(const Vec3& radiance);

    Vec3 evaluate(const Vec3& normal) const;
};

// Integrates the equirectangular image over the sphere, each texel weighted by
// its solid angle.
RadianceSH projectEquirect(const HdrImage& equirect);
} // namespace BlenderSupport
