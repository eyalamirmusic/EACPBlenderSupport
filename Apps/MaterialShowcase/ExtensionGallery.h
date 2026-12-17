#pragma once

#include <BlenderSupport/BlenderSupport.h>

#include <string_view>

namespace MaterialShowcaseDemo
{
using namespace BlenderSupport;

// One column per implemented KHR_materials_* extension, left to right.
enum class GalleryColumn
{
    EmissiveStrength,
    Unlit,
    Ior,
    Specular,
    Clearcoat,
    Transmission,
    Volume
};

constexpr auto galleryColumnCount = 7;

GalleryColumn galleryColumn(int index);
std::string_view extensionName(GalleryColumn column);
std::string_view sweepDescription(GalleryColumn column);

// The column's material at sweep position t, from 0 (bottom) to 1 (top). A
// volume is as thick as a sphere of sphereRadius.
Material galleryMaterial(GalleryColumn column, float t, float sphereRadius);

struct ExtensionGallerySettings
{
    int steps = 5;
    float spacing = 1.f;
    SphereSettings sphere {.radius = 0.42f, .segments = 48, .rings = 24};
};

// Spheres in the z = 0 plane, facing +Z, centred on the origin, laid out as
// makeMaterialGrid lays its own: the extension changes along X, the sweep
// rises along Y, the node index being step * galleryColumnCount + column.
Model makeExtensionGallery(const ExtensionGallerySettings& settings = {});
} // namespace MaterialShowcaseDemo
