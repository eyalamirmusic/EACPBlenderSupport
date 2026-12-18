#pragma once

#include "../Model/Model.h"

#include <numbers>

namespace BlenderSupport
{
// A KHR_lights_punctual light placed in the world. Intensities keep glTF's
// units: lux (lm/m^2) for directional lights, candela (lm/sr) for point and
// spot lights, used as-is the way the Khronos glTF-Sample-Renderer does, so a
// file exported from Blender with the "Standard" lighting mode renders at its
// physical scale and exposure brings it into range.
struct PunctualLight
{
    LightType type = LightType::Directional;
    Vec3 position;
    // The direction the light travels: the node's local -Z in world space.
    Vec3 direction {0, 0, -1};
    Vec3 colour {1, 1, 1};
    float intensity = 1;
    // 0 means unlimited: inverse-square falloff only.
    float range = 0;
    float innerConeAngle = 0;
    float outerConeAngle = std::numbers::pi_v<float> / 4;
    // Whether the light gets a shadow map when the renderer's shadows are on
    // (see assignShadowSlots for how many of each kind fit).
    bool castsShadows = true;
};

// Spot cone attenuation as saturate(cos(angle) * scale + offset)^2, the form
// glTF-Sample-Renderer uses. Directional and point lights get scale 0 and
// offset 1, which leaves them unattenuated.
struct SpotConeFactors
{
    float scale = 0;
    float offset = 1;
};

SpotConeFactors spotConeFactors(const PunctualLight& light);

// A glTF light placed by its node's world matrix: at the node's origin,
// shining along its local -Z. A range of none becomes 0, unlimited.
PunctualLight placeLight(const Light& source, const Mat4& world);

// A white directional light travelling along `travel`, in lux.
PunctualLight makeSunLight(const Vec3& travel, float lux = 3.f);

// A white point light, in candela, with no range limit.
PunctualLight makePointLight(const Vec3& position, float candela = 12.f);

// A white spot light at `position` aimed at `target`, in candela, its cone
// angles in radians.
PunctualLight makeSpotLight(const Vec3& position,
                            const Vec3& target,
                            float candela = 20.f,
                            float innerConeAngle = 0.5f,
                            float outerConeAngle = 0.8f);

// The custom property (glTF extras) on a light's object that, set false,
// keeps the light from casting shadows: so a file chooses which of its
// lights take the shadow maps there are.
inline constexpr auto castsShadowsProperty = "castsShadows";

// Every light node reachable from the scene, with its world transform applied
// and castsShadows from its node's castsShadowsProperty (true without one).
Vector<PunctualLight> gatherSceneLights(const Model& model);

// A key, fill and rim set of directional lights (lux), fixed in world space
// with Y up, for files that carry no lights of their own.
Vector<PunctualLight> defaultLightRig();

Vector<PunctualLight> sceneLightsOrDefaultRig(const Model& model);
} // namespace BlenderSupport
