#include "PunctualLights.h"

#include "SceneTraversal.h"

#include <algorithm>
#include <cmath>

namespace BlenderSupport
{
namespace
{
Vec3 normalizedOr(const Vec3& value, const Vec3& fallback)
{
    auto size = length(value);
    return size > 1e-8f ? value * (1.f / size) : fallback;
}

Vec3 worldDirection(const Mat4& world)
{
    auto travel = world * Vec4 {0.f, 0.f, -1.f, 0.f};
    return normalizedOr({travel.x, travel.y, travel.z}, {0.f, 0.f, -1.f});
}

PunctualLight
    directional(const Vec3& travel, const Vec3& colour, float lux, bool castsShadows)
{
    auto light = PunctualLight {};
    light.type = LightType::Directional;
    light.direction = normalize(travel);
    light.colour = colour;
    light.intensity = lux;
    light.castsShadows = castsShadows;
    return light;
}
} // namespace

PunctualLight placeLight(const Light& source, const Mat4& world)
{
    auto light = PunctualLight {};
    light.type = source.type;
    light.position = transformPoint(world, Vec3 {});
    light.direction = worldDirection(world);
    light.colour = source.colour;
    light.intensity = source.intensity;
    light.range = source.range.value_or(0.f);
    light.innerConeAngle = source.innerConeAngle;
    light.outerConeAngle = source.outerConeAngle;
    return light;
}

PunctualLight makeSunLight(const Vec3& travel, float lux)
{
    auto light = PunctualLight {};
    light.type = LightType::Directional;
    light.direction = normalize(travel);
    light.intensity = lux;
    return light;
}

PunctualLight makePointLight(const Vec3& position, float candela)
{
    auto light = PunctualLight {};
    light.type = LightType::Point;
    light.position = position;
    light.intensity = candela;
    return light;
}

PunctualLight makeSpotLight(const Vec3& position,
                            const Vec3& target,
                            float candela,
                            float innerConeAngle,
                            float outerConeAngle)
{
    auto light = PunctualLight {};
    light.type = LightType::Spot;
    light.position = position;
    light.direction = normalize(target - position);
    light.intensity = candela;
    light.innerConeAngle = innerConeAngle;
    light.outerConeAngle = outerConeAngle;
    return light;
}

SpotConeFactors spotConeFactors(const PunctualLight& light)
{
    if (light.type != LightType::Spot)
        return {};

    auto outerCos = std::cos(light.outerConeAngle);
    auto innerCos = std::cos(std::min(light.innerConeAngle, light.outerConeAngle));
    auto scale = 1.f / std::max(innerCos - outerCos, 1e-3f);
    return {scale, -outerCos * scale};
}

Vector<PunctualLight> gatherSceneLights(const Model& model)
{
    auto lights = Vector<PunctualLight> {};

    auto collect = [&](int nodeIndex, const Mat4& world)
    {
        const auto& node = model.nodes[nodeIndex];
        auto lightIndex = node.lightIndex;

        if (lightIndex < 0 || lightIndex >= model.lights.size())
            return;

        auto light = placeLight(model.lights[lightIndex], world);
        light.castsShadows =
            node.extras.getBool(castsShadowsProperty).value_or(true);
        lights.add(light);
    };

    visitSceneNodes(model, collect);
    return lights;
}

Vector<PunctualLight> defaultLightRig()
{
    auto rig = Vector<PunctualLight> {};
    rig.add(directional({-0.5f, -0.8f, -0.6f}, {1.f, 0.96f, 0.9f}, 3.f, true));
    rig.add(directional({0.8f, -0.3f, -0.5f}, {0.85f, 0.9f, 1.f}, 1.f, false));
    rig.add(directional({0.2f, -0.5f, 0.9f}, {1.f, 1.f, 1.f}, 2.f, false));
    return rig;
}

Vector<PunctualLight> sceneLightsOrDefaultRig(const Model& model)
{
    auto lights = gatherSceneLights(model);
    return lights.empty() ? defaultLightRig() : lights;
}
} // namespace BlenderSupport
