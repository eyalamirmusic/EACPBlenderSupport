#include "LightShaftPrograms.h"

#include "../Shadows/LocalShadowReceivers.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace EACPModels::Blocks
{
using namespace eacp::GPU;

namespace
{
constexpr auto inverseFourPi = 0.25f / std::numbers::pi_v<float>;

Float fractionOf(const Float& value)
{
    return value - floor(value);
}

// Interleaved gradient noise (Jimenez 2014), moved on by the golden ratio each
// frame: a per-pixel offset whose neighbours differ, cheap to blur away.
Float marchJitter(const Float2& pixel, const Float& frame)
{
    auto noise = fractionOf(
        52.9829189f * fractionOf(pixel.x() * 0.06711056f + pixel.y() * 0.00583715f));
    return fractionOf(noise + frame * 0.61803399f);
}
} // namespace

float henyeyGreenstein(float cosTheta, float g)
{
    auto g2 = g * g;
    auto denominator = std::max(1.f + g2 - 2.f * g * cosTheta, 1e-4f);
    return inverseFourPi * (1.f - g2) / (denominator * std::sqrt(denominator));
}

Float henyeyGreenstein(const Float& cosTheta, const Float& g)
{
    auto g2 = g * g;
    auto denominator = max(1.f + g2 - 2.f * g * cosTheta, 1e-4f);
    return inverseFourPi * (1.f - g2) / (denominator * sqrt(denominator));
}

LightShaftMarchProgram::LightShaftMarchProgram()
{
    motionImage.sampling = {TextureFilter::Nearest, TextureAddressMode::Clamp};
    spotMaps.sampling = TextureSampling {
        TextureFilter::Linear, TextureAddressMode::Clamp, TextureCompare::LessEqual};
    compile();
    setVertices(fullscreenCorners);
}

void LightShaftMarchProgram::define()
{
    auto corner = vertexInput(&FullscreenCornerVertex::position);
    setPosition(float4(corner, 0.f, 1.f));

    auto pixel = fragmentCoordinate().xy();
    auto uv = pixel * target.xy();
    auto depth = sampleLevel(motionImage, uv, 0.f).z();
    auto ndcX = uv.x() * 2.f - 1.f;
    auto ndcY = 1.f - uv.y() * 2.f;
    auto through =
        camera.forward.xyz() + camera.right.xyz() * ndcX + camera.up.xyz() * ndcY;
    auto rayDirection = normalize(through);

    auto steps = max(march.z(), 1.f);
    auto endDepth = clamp(depth, 0.f, march.w());
    auto stepDepth = endDepth / steps;
    auto stepLength = length(through) * stepDepth;
    auto density = march.x();
    auto anisotropy = march.y();
    auto jitter = marchJitter(pixel, target.z());
    auto unlitNormal = rayDirection * 0.f;

    auto sunTravel = normalize(sunLight.xyz());
    auto sunPhase = henyeyGreenstein(dot(sunTravel, -rayDirection), anisotropy);

    auto sunVisibility = [&](const Float3& world)
    {
        auto clipInCascade = [&](const Float& cascade, const Float3& point)
        {
            auto at = float4(point, 1.f);
            return select(cascade < 0.5f,
                          sun.viewProjections[0] * at,
                          select(cascade < 1.5f,
                                 sun.viewProjections[1] * at,
                                 select(cascade < 2.5f,
                                        sun.viewProjections[2] * at,
                                        sun.viewProjections[3] * at)));
        };
        auto lookup = CascadedShadowLookup {
            .maps = sun.maps,
            .clipInCascade = clipInCascade,
            .viewDepth = dot(world, sun.viewDepthAxis.xyz()) + sun.viewDepthAxis.w(),
            .farDistances = sun.farDistances,
            .blendStartDistances = sun.blendStartDistances,
            .texelWorldSizes = sun.texelWorldSizes,
            .numCascades = sun.parameters.w(),
            .filterRadius = sun.parameters.y(),
            .normalOffsetTexels = sun.parameters.z() * 0.f,
            .fadesIntoNextCascade = false};
        return sampleCascadedShadow(
            *this, lookup, ShadowFilter::Single, world, unlitNormal);
    };

    auto spotVisibility = [&](const Float3& world)
    {
        auto lookup =
            SpotShadowLookup {.maps = spotMaps,
                              .layer = toInt(spotPlacement.w()),
                              .clipOf = [&](const Float3& point)
                              { return spotViewProjection * float4(point, 1.f); },
                              .lightPosition = spotPlacement.xyz(),
                              .lightAxis = normalize(spotAxis.xyz()),
                              .texelWorldSizePerDistance = spotAxis.w(),
                              .filterRadius = spotAxis.w() * 0.f,
                              .normalOffsetTexels = spotAxis.w() * 0.f};
        return sampleSpotShadow(
            *this, lookup, ShadowFilter::Single, world, unlitNormal);
    };

    auto scattered = var(float3(constant(0.f), 0.f, 0.f));
    auto transmittance = var(constant(1.f));
    auto step = var(constant(0.f));

    auto marchStep = [&]
    {
        auto t = (step.get() + jitter) * stepDepth;
        auto world = camera.eye.xyz() + through * t;

        auto sunShadow = var(constant(1.f));
        ifThen(sunRadiance.w() > 0.5f && sunLight.w() > 0.5f,
               [&] { sunShadow = sunVisibility(world); });
        auto fromSun =
            sunRadiance.xyz() * (sunRadiance.w() * sunPhase * sunShadow.get());

        auto toSpot = spotPlacement.xyz() - world;
        auto distanceSquared = max(dot(toSpot, toSpot), 1e-4f);
        auto towardSpot = toSpot * rsqrt(distanceSquared);
        auto cone = clamp(dot(normalize(spotAxis.xyz()), -towardSpot) * spotCone.x()
                              + spotCone.y(),
                          0.f,
                          1.f);
        auto range = spotCone.z();
        auto ratio = distanceSquared / max(range * range, 1e-8f);
        auto window = clamp(1.f - ratio * ratio, 0.f, 1.f);
        auto rangeFade = select(range > 0.f, window * window, 1.f);
        auto spotShadow = var(constant(1.f));
        ifThen(spotRadiance.w() > 0.5f && spotCone.w() > 0.5f && cone > 0.f,
               [&] { spotShadow = spotVisibility(world); });
        auto spotPhase = henyeyGreenstein(dot(towardSpot, rayDirection), anisotropy);
        auto fromSpot = spotRadiance.xyz()
                        * (spotRadiance.w() * cone * cone * rangeFade
                           / distanceSquared * spotPhase * spotShadow.get());

        scattered =
            scattered.get()
            + (fromSun + fromSpot) * (transmittance.get() * density * stepLength);
        transmittance = transmittance.get() * exp(-density * stepLength);
        step = step.get() + 1.f;
    };

    loop(step.get() < steps, marchStep);

    setFragment(float4(scattered.get(), 1.f));
}

LightShaftCompositeProgram::LightShaftCompositeProgram()
{
    sceneImage.sampling = {TextureFilter::Nearest, TextureAddressMode::Clamp};
    scatteringImage.sampling = {TextureFilter::Linear, TextureAddressMode::Clamp};
    compile();
    setVertices(fullscreenCorners);
}

void LightShaftCompositeProgram::define()
{
    auto corner = vertexInput(&FullscreenCornerVertex::position);
    setPosition(float4(corner, 0.f, 1.f));

    auto uv = fragmentCoordinate().xy() * texelSize.xy();
    auto scene = sampleLevel(sceneImage, uv, 0.f);
    auto scattering = sampleLevel(scatteringImage, uv, 0.f).xyz();
    setFragment(float4(scene.xyz() + scattering * strength.x(), scene.w()));
}
} // namespace EACPModels::Blocks
