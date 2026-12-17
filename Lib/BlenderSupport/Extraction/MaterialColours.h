#pragma once

#include "../Model/Model.h"

#include <optional>
#include <string>
#include <string_view>

namespace BlenderSupport
{
// The sRGB transfer function and its inverse, per channel. The Vec3 and Vec4
// overloads convert red, green and blue and leave alpha as it is.
float convertSrgbToLinear(float channel);
float convertLinearToSrgb(float channel);
Vec3 convertSrgbToLinear(const Vec3& colour);
Vec3 convertLinearToSrgb(const Vec3& colour);
Vec4 convertSrgbToLinear(const Vec4& colour);
Vec4 convertLinearToSrgb(const Vec4& colour);

// glTF stores baseColorFactor linear; Blender's colour pickers show sRGB.
Vec4 getBaseColourInLinear(const Material& material);
Vec4 getBaseColourInSrgb(const Material& material);

// The first material called `name`, or -1 when none is.
int findMaterialIndex(const Model& model, std::string_view name);

struct MaterialColour final
{
    int materialIndex = -1;
    std::string name;
    Vec4 linear {1.f, 1.f, 1.f, 1.f};
    Vec4 srgb {1.f, 1.f, 1.f, 1.f};
};

// One entry per material, in the model's order.
Vector<MaterialColour> listMaterialColours(const Model& model);

// A game's own colours for materials, looked up by material name, so a model
// can be tinted by the game rather than by what its file says. Colours are
// stored linear; setSrgbColour converts on the way in.
struct MaterialPalette final
{
    struct Entry final
    {
        std::string materialName;
        Vec4 linearColour {1.f, 1.f, 1.f, 1.f};
    };

    // Replaces any colour already set for the name.
    void setLinearColour(std::string_view materialName, const Vec4& linearColour);
    void setSrgbColour(std::string_view materialName, const Vec4& srgbColour);

    std::optional<Vec4> findLinearColour(std::string_view materialName) const;

    // The palette's colour for the material's name, else its base colour.
    Vec4 getLinearColourFor(const Material& material) const;

    // The palette's colour for the model's material, else its base colour; white
    // for -1 or an index out of range, glTF's colour for a primitive with no
    // material.
    Vec4 getLinearColourFor(const Model& model, int materialIndex) const;

    bool empty() const { return entries.empty(); }

    Vector<Entry> entries;
};
} // namespace BlenderSupport
