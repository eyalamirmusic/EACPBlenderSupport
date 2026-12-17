#pragma once

#include "Extras.h"
#include "Texture.h"

#include <limits>
#include <optional>

namespace BlenderSupport
{
enum class AlphaMode
{
    Opaque,
    Mask,
    Blend
};

// KHR_materials_specular: the dielectric reflection's strength (the texture's
// alpha) and tint (the colour texture's sRGB rgb).
struct SpecularLayer
{
    float factor = 1;
    TextureSlot texture;
    Vec3 colourFactor {1, 1, 1};
    TextureSlot colourTexture;
};

// KHR_materials_clearcoat: a smooth dielectric coat over the base, its
// strength from the texture's red, its roughness from its texture's green.
struct ClearcoatLayer
{
    float factor = 0;
    TextureSlot texture;
    float roughnessFactor = 0;
    TextureSlot roughnessTexture;
    TextureSlot normalTexture;
    float normalScale = 1;
};

// KHR_materials_transmission: the share of the diffuse base that light passes
// through instead, from the texture's red.
struct TransmissionLayer
{
    float factor = 0;
    TextureSlot texture;
};

// KHR_materials_volume: the thickness (the texture's green, in the mesh's
// units) and the colour light fades to over attenuationDistance inside it.
struct VolumeLayer
{
    float thicknessFactor = 0;
    TextureSlot thicknessTexture;
    float attenuationDistance = std::numeric_limits<float>::infinity();
    Vec3 attenuationColour {1, 1, 1};
};

struct Material
{
    std::string name;
    Vec4 baseColourFactor {1, 1, 1, 1};
    TextureSlot baseColourTexture;
    float metallicFactor = 1;
    float roughnessFactor = 1;
    TextureSlot metallicRoughnessTexture;
    TextureSlot normalTexture;
    float normalScale = 1;
    TextureSlot occlusionTexture;
    float occlusionStrength = 1;
    TextureSlot emissiveTexture;
    Vec3 emissiveFactor;
    float emissiveStrength = 1;
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    bool unlit = false;

    // KHR_materials_ior, and the extensions present on the material.
    float ior = 1.5f;
    std::optional<SpecularLayer> specular;
    std::optional<ClearcoatLayer> clearcoat;
    std::optional<TransmissionLayer> transmission;
    std::optional<VolumeLayer> volume;

    Extras extras;
};
} // namespace BlenderSupport
