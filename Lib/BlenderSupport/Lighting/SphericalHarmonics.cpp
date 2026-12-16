#include "SphericalHarmonics.h"
#include "Directions.h"

#include <eacp/Core/Maths/Constants.h>

#include <cmath>

namespace BlenderSupport
{
using eacp::Maths::pi;

namespace
{
constexpr auto band0 = 0.282095f;
constexpr auto band1 = 0.488603f;
constexpr auto band2 = 1.092548f;
constexpr auto band2Zonal = 0.315392f;
constexpr auto band2Sectoral = 0.546274f;

// The clamped-cosine lobe's band weights over pi: pi, 2pi/3 and pi/4 each
// divided by the Lambert pi.
constexpr auto lambertBand0 = 1.f;
constexpr auto lambertBand1 = 2.f / 3.f;
constexpr auto lambertBand2 = 1.f / 4.f;

Array<float, shCoefficientCount> polynomialTerms(const Vec3& n)
{
    return {1.f,
            n.y,
            n.z,
            n.x,
            n.x * n.y,
            n.y * n.z,
            3.f * n.z * n.z - 1.f,
            n.x * n.z,
            n.x * n.x - n.y * n.y};
}

constexpr Array<float, shCoefficientCount> basisConstants()
{
    return {
        band0, band1, band1, band1, band2, band2, band2Zonal, band2, band2Sectoral};
}

constexpr Array<float, shCoefficientCount> lambertWeights()
{
    return {lambertBand0,
            lambertBand1,
            lambertBand1,
            lambertBand1,
            lambertBand2,
            lambertBand2,
            lambertBand2,
            lambertBand2,
            lambertBand2};
}

Vec3 unitOrUp(const Vec3& direction)
{
    auto size = length(direction);
    return size > 1e-12f ? direction / size : Vec3 {0.f, 1.f, 0.f};
}
} // namespace

Array<float, shCoefficientCount> shBasis(const Vec3& unitDirection)
{
    auto terms = polynomialTerms(unitDirection);
    auto constants = basisConstants();

    for (int i = 0; i < shCoefficientCount; ++i)
        terms[i] *= constants[i];

    return terms;
}

Vec3 RadianceSH::evaluate(const Vec3& direction) const
{
    auto basis = shBasis(unitOrUp(direction));
    auto result = Vec3 {};

    for (int i = 0; i < shCoefficientCount; ++i)
        result += coefficients[i] * basis[i];

    return result;
}

IrradianceSH IrradianceSH::fromRadiance(const RadianceSH& radiance)
{
    auto constants = basisConstants();
    auto weights = lambertWeights();
    auto irradiance = IrradianceSH {};

    for (int i = 0; i < shCoefficientCount; ++i)
    {
        auto folded = radiance.coefficients[i] * (constants[i] * weights[i]);
        irradiance.coefficients[i] = {folded.x, folded.y, folded.z, 0.f};
    }

    return irradiance;
}

IrradianceSH IrradianceSH::constant(const Vec3& radiance)
{
    auto irradiance = IrradianceSH {};
    irradiance.coefficients[0] = {radiance.x, radiance.y, radiance.z, 0.f};
    return irradiance;
}

Vec3 IrradianceSH::evaluate(const Vec3& normal) const
{
    auto terms = polynomialTerms(unitOrUp(normal));
    auto result = Vec3 {};

    for (int i = 0; i < shCoefficientCount; ++i)
        result += coefficients[i].xyz() * terms[i];

    return result;
}

RadianceSH projectEquirect(const HdrImage& equirect)
{
    auto projection = RadianceSH {};

    if (!equirect.isValid())
        return projection;

    auto texelAzimuth = 2.f * pi / static_cast<float>(equirect.width);
    auto texelPolar = pi / static_cast<float>(equirect.height);
    auto totalWeight = 0.0;
    auto sums = Array<Array<double, 3>, shCoefficientCount> {};

    for (int i = 0; i < shCoefficientCount; ++i)
        sums[i] = Array<double, 3> {0.0, 0.0, 0.0};

    for (int y = 0; y < equirect.height; ++y)
    {
        auto v =
            (static_cast<float>(y) + 0.5f) / static_cast<float>(equirect.height);
        auto solidAngle = texelAzimuth * texelPolar * std::sin(v * pi);

        for (int x = 0; x < equirect.width; ++x)
        {
            auto u =
                (static_cast<float>(x) + 0.5f) / static_cast<float>(equirect.width);
            auto basis = shBasis(equirectDirection({u, v}));
            auto radiance = equirect.at(x, y);

            for (int i = 0; i < shCoefficientCount; ++i)
            {
                auto weight = static_cast<double>(basis[i] * solidAngle);
                sums[i][0] += radiance.x * weight;
                sums[i][1] += radiance.y * weight;
                sums[i][2] += radiance.z * weight;
            }

            totalWeight += solidAngle;
        }
    }

    auto normalisation = 4.0 * static_cast<double>(pi) / totalWeight;

    for (int i = 0; i < shCoefficientCount; ++i)
        projection.coefficients[i] = {
            static_cast<float>(sums[i][0] * normalisation),
            static_cast<float>(sums[i][1] * normalisation),
            static_cast<float>(sums[i][2] * normalisation)};

    return projection;
}
} // namespace BlenderSupport
