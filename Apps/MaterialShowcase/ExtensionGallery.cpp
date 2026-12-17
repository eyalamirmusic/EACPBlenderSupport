#include "ExtensionGallery.h"

#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>

namespace MaterialShowcaseDemo
{
namespace
{
float mix(float from, float to, float t)
{
    return from + (to - from) * t;
}

float centredOffset(int index, int steps, float spacing)
{
    return (static_cast<float>(index) - static_cast<float>(steps - 1) * 0.5f)
           * spacing;
}

Material dielectric(const Vec3& colour, float roughness)
{
    auto material = Material {};
    material.baseColourFactor = {colour.x, colour.y, colour.z, 1.f};
    material.metallicFactor = 0.f;
    material.roughnessFactor = roughness;
    return material;
}

Material emissiveStrength(float t)
{
    auto material = dielectric({0.04f, 0.04f, 0.04f}, 0.5f);
    material.emissiveFactor = {0.25f, 0.1f, 0.02f};
    material.emissiveStrength = std::exp2(4.f * t);
    return material;
}

Material unlit(float t)
{
    auto brightness = mix(0.2f, 1.f, t);
    auto material =
        dielectric({0.2f * brightness, 0.55f * brightness, 0.95f * brightness}, 1.f);
    material.unlit = true;
    return material;
}

Material darkGloss()
{
    return dielectric({0.1f, 0.12f, 0.15f}, 0.08f);
}

Material ior(float t)
{
    auto material = darkGloss();
    material.ior = mix(1.f, 2.5f, t);
    return material;
}

Material specular(float t)
{
    auto material = darkGloss();
    material.specular = SpecularLayer {.factor = t};
    return material;
}

Material clearcoat(float t)
{
    auto material = dielectric({0.6f, 0.05f, 0.03f}, 0.6f);
    material.clearcoat = ClearcoatLayer {.factor = t, .roughnessFactor = 0.04f};
    return material;
}

Material transmission(float t)
{
    auto material = dielectric({0.75f, 0.9f, 1.f}, 0.05f);
    material.transmission = TransmissionLayer {.factor = t};
    return material;
}

// Light fades to the attenuation colour over 4 down to 1/4 of the units the
// sphere's diameter spans.
Material volume(float t, float diameter)
{
    auto material = dielectric({1.f, 1.f, 1.f}, 0.05f);
    material.transmission = TransmissionLayer {.factor = 1.f};
    material.volume =
        VolumeLayer {.thicknessFactor = diameter,
                     .attenuationDistance = 4.f * std::pow(1.f / 16.f, t),
                     .attenuationColour = {1.f, 0.4f, 0.15f}};
    return material;
}
} // namespace

GalleryColumn galleryColumn(int index)
{
    return static_cast<GalleryColumn>(std::clamp(index, 0, galleryColumnCount - 1));
}

std::string_view extensionName(GalleryColumn column)
{
    switch (column)
    {
        case GalleryColumn::EmissiveStrength:
            return "KHR_materials_emissive_strength";
        case GalleryColumn::Unlit:
            return "KHR_materials_unlit";
        case GalleryColumn::Ior:
            return "KHR_materials_ior";
        case GalleryColumn::Specular:
            return "KHR_materials_specular";
        case GalleryColumn::Clearcoat:
            return "KHR_materials_clearcoat";
        case GalleryColumn::Transmission:
            return "KHR_materials_transmission";
        case GalleryColumn::Volume:
            return "KHR_materials_volume";
    }

    return {};
}

std::string_view sweepDescription(GalleryColumn column)
{
    switch (column)
    {
        case GalleryColumn::EmissiveStrength:
            return "strength 1 to 16 on a dim orange emission";
        case GalleryColumn::Unlit:
            return "unlit base colour, dark to bright";
        case GalleryColumn::Ior:
            return "ior 1.0 to 2.5 on dark gloss";
        case GalleryColumn::Specular:
            return "specular factor 0 to 1 on dark gloss";
        case GalleryColumn::Clearcoat:
            return "clearcoat factor 0 to 1 on rough red";
        case GalleryColumn::Transmission:
            return "transmission factor 0 to 1 on pale blue";
        case GalleryColumn::Volume:
            return "attenuation distance 4 to 1/4 diameters, orange";
    }

    return {};
}

Material galleryMaterial(GalleryColumn column, float t, float sphereRadius)
{
    switch (column)
    {
        case GalleryColumn::EmissiveStrength:
            return emissiveStrength(t);
        case GalleryColumn::Unlit:
            return unlit(t);
        case GalleryColumn::Ior:
            return ior(t);
        case GalleryColumn::Specular:
            return specular(t);
        case GalleryColumn::Clearcoat:
            return clearcoat(t);
        case GalleryColumn::Transmission:
            return transmission(t);
        case GalleryColumn::Volume:
            return volume(t, 2.f * sphereRadius);
    }

    return {};
}

Model makeExtensionGallery(const ExtensionGallerySettings& settings)
{
    auto steps = std::max(settings.steps, 1);

    auto model = Model {};
    auto scene = Scene {};
    scene.name = "ExtensionGallery";

    for (int step = 0; step < steps; ++step)
    {
        for (int columnIndex = 0; columnIndex < galleryColumnCount; ++columnIndex)
        {
            auto column = galleryColumn(columnIndex);
            auto t = gridFactor(step, steps);
            auto material = galleryMaterial(column, t, settings.sphere.radius);
            material.name =
                eacp::Strings::format("{} {:.2f}", extensionName(column), t);

            auto sphereSettings = settings.sphere;
            sphereSettings.materialIndex = model.materials.size();

            auto mesh = Mesh {};
            mesh.name = material.name;
            mesh.primitives.add(makeUvSphere(sphereSettings));
            mesh.bounds = mesh.primitives[0].bounds;

            auto node = Node {};
            node.name = material.name;
            node.meshIndex = model.meshes.size();
            node.local.translation = {
                centredOffset(columnIndex, galleryColumnCount, settings.spacing),
                centredOffset(step, steps, settings.spacing),
                0.f};

            model.bounds.include(
                mesh.bounds.transformed(Mat4::translation(node.local.translation)));

            scene.roots.add(model.nodes.size());
            model.materials.add(std::move(material));
            model.meshes.add(std::move(mesh));
            model.nodes.add(std::move(node));
        }
    }

    model.scenes.add(std::move(scene));
    model.defaultScene = 0;
    return model;
}
} // namespace MaterialShowcaseDemo
