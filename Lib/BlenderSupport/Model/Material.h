#pragma once

#include "Texture.h"

namespace BlenderSupport
{
enum class AlphaMode
{
    Opaque,
    Mask,
    Blend
};

struct Material
{
    std::string name;
    eacp::Maths::Vec4 baseColourFactor {1, 1, 1, 1};
    TextureSlot baseColourTexture;
    float metallicFactor = 1;
    float roughnessFactor = 1;
    TextureSlot metallicRoughnessTexture;
    TextureSlot normalTexture;
    float normalScale = 1;
    TextureSlot occlusionTexture;
    float occlusionStrength = 1;
    TextureSlot emissiveTexture;
    eacp::Maths::Vec3 emissiveFactor;
    float emissiveStrength = 1;
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    bool unlit = false;
};
} // namespace BlenderSupport
