#include "MaterialColours.h"

#include <cmath>

namespace BlenderSupport
{
float convertSrgbToLinear(float channel)
{
    if (channel <= 0.04045f)
        return channel / 12.92f;

    return std::pow((channel + 0.055f) / 1.055f, 2.4f);
}

float convertLinearToSrgb(float channel)
{
    if (channel <= 0.0031308f)
        return channel * 12.92f;

    return 1.055f * std::pow(channel, 1.f / 2.4f) - 0.055f;
}

Vec3 convertSrgbToLinear(const Vec3& colour)
{
    return {convertSrgbToLinear(colour.x),
            convertSrgbToLinear(colour.y),
            convertSrgbToLinear(colour.z)};
}

Vec3 convertLinearToSrgb(const Vec3& colour)
{
    return {convertLinearToSrgb(colour.x),
            convertLinearToSrgb(colour.y),
            convertLinearToSrgb(colour.z)};
}

Vec4 convertSrgbToLinear(const Vec4& colour)
{
    auto rgb = convertSrgbToLinear(colour.xyz());
    return {rgb.x, rgb.y, rgb.z, colour.w};
}

Vec4 convertLinearToSrgb(const Vec4& colour)
{
    auto rgb = convertLinearToSrgb(colour.xyz());
    return {rgb.x, rgb.y, rgb.z, colour.w};
}

Vec4 getBaseColourInLinear(const Material& material)
{
    return material.baseColourFactor;
}

Vec4 getBaseColourInSrgb(const Material& material)
{
    return convertLinearToSrgb(material.baseColourFactor);
}

int findMaterialIndex(const Model& model, std::string_view name)
{
    for (int index = 0; index < model.materials.size(); ++index)
        if (model.materials[index].name == name)
            return index;

    return -1;
}

Vector<MaterialColour> listMaterialColours(const Model& model)
{
    auto colours = Vector<MaterialColour> {};
    colours.reserve(model.materials.getSize());

    for (int index = 0; index < model.materials.size(); ++index)
    {
        const auto& material = model.materials[index];
        colours.add(MaterialColour {index,
                                    material.name,
                                    getBaseColourInLinear(material),
                                    getBaseColourInSrgb(material)});
    }

    return colours;
}

void MaterialPalette::setLinearColour(std::string_view materialName,
                                      const Vec4& linearColour)
{
    for (auto& entry: entries)
    {
        if (entry.materialName == materialName)
        {
            entry.linearColour = linearColour;
            return;
        }
    }

    entries.add(Entry {std::string(materialName), linearColour});
}

void MaterialPalette::setSrgbColour(std::string_view materialName,
                                    const Vec4& srgbColour)
{
    setLinearColour(materialName, convertSrgbToLinear(srgbColour));
}

std::optional<Vec4>
    MaterialPalette::findLinearColour(std::string_view materialName) const
{
    for (const auto& entry: entries)
        if (entry.materialName == materialName)
            return entry.linearColour;

    return std::nullopt;
}

Vec4 MaterialPalette::getLinearColourFor(const Material& material) const
{
    return findLinearColour(material.name).value_or(getBaseColourInLinear(material));
}

Vec4 MaterialPalette::getLinearColourFor(const Model& model, int materialIndex) const
{
    if (materialIndex < 0 || materialIndex >= model.materials.size())
        return {1.f, 1.f, 1.f, 1.f};

    return getLinearColourFor(model.materials[materialIndex]);
}
} // namespace BlenderSupport
