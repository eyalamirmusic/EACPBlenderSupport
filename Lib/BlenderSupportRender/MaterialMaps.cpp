#include "MaterialMaps.h"

#include <eacp/Graphics/Image/Image.h>
#include <eacp/Graphics/Image/ImageOps.h>

#include <algorithm>
#include <cstdint>

namespace BlenderSupport::Render
{
namespace
{
using eacp::Graphics::Image;

const ImageData* imageOf(const Model& model, int texture)
{
    if (texture < 0 || texture >= model.textures.size())
        return nullptr;

    auto index = model.textures[texture].imageIndex;
    if (index < 0 || index >= model.images.size())
        return nullptr;

    const auto& image = model.images[index];
    auto expectedBytes = static_cast<std::int64_t>(image.width) * image.height * 4;
    auto usable = image.width > 0 && image.height > 0
                  && static_cast<std::int64_t>(image.rgba.size()) >= expectedBytes;
    return usable ? &image : nullptr;
}

int layerOf(MaterialMapLayout& layout, int texture)
{
    auto found = std::find(layout.textures.begin(), layout.textures.end(), texture);
    if (found != layout.textures.end())
        return static_cast<int>(found - layout.textures.begin());

    layout.textures.add(texture);
    return layout.textures.size() - 1;
}

Vector<std::uint8_t> resized(const ImageData& image, int width, int height)
{
    auto byteCount = static_cast<std::size_t>(image.width) * image.height * 4;
    auto pixels = Vector<std::uint8_t> {};
    pixels.assign(image.rgba.begin(), image.rgba.begin() + byteCount);

    if (image.width == width && image.height == height)
        return pixels;

    auto source = Image {image.width, image.height, std::move(pixels)};
    return eacp::Graphics::resizeBilinear(source, width, height).pixels();
}
} // namespace

Array<TextureSlot, materialMapCount> materialMapSlots(const Material& material)
{
    auto slots = Array<TextureSlot, materialMapCount> {};
    auto place = [&](MaterialMap map, const TextureSlot& slot)
    { slots[indexOf(map)] = slot; };

    if (const auto& specular = material.specular)
    {
        place(MaterialMap::specular, specular->texture);
        place(MaterialMap::specularColour, specular->colourTexture);
    }

    if (const auto& clearcoat = material.clearcoat)
    {
        place(MaterialMap::clearcoat, clearcoat->texture);
        place(MaterialMap::clearcoatRoughness, clearcoat->roughnessTexture);
        place(MaterialMap::clearcoatNormal, clearcoat->normalTexture);
    }

    if (const auto& transmission = material.transmission)
        place(MaterialMap::transmission, transmission->texture);

    if (const auto& volume = material.volume)
        place(MaterialMap::thickness, volume->thicknessTexture);

    return slots;
}

MaterialMapLayout materialMapLayout(const Model& model, const Material& material)
{
    auto layout = MaterialMapLayout {};
    layout.layers.fill(-1);
    auto slots = materialMapSlots(material);

    for (int map = 0; map < materialMapCount; ++map)
    {
        auto texture = slots[map].textureIndex;
        const auto* image = imageOf(model, texture);
        if (image == nullptr)
            continue;

        layout.layers[map] = layerOf(layout, texture);
        layout.width = std::max(layout.width, image->width);
        layout.height = std::max(layout.height, image->height);
    }

    layout.width = std::min(layout.width, maxMaterialMapSize);
    layout.height = std::min(layout.height, maxMaterialMapSize);
    return layout;
}

Vector<std::uint8_t> materialMapPixels(const Model& model,
                                       const MaterialMapLayout& layout)
{
    auto pixels = Vector<std::uint8_t> {};
    auto layerBytes = static_cast<std::size_t>(layout.width) * layout.height * 4;
    pixels.resize(layerBytes * layout.textures.getSize());

    for (int layer = 0; layer < layout.textures.size(); ++layer)
    {
        auto texture = layout.textures[layer];
        auto layerPixels =
            resized(*imageOf(model, texture), layout.width, layout.height);
        if (layerPixels.getSize() < layerBytes)
            continue;

        std::copy(layerPixels.begin(),
                  layerPixels.begin() + static_cast<std::ptrdiff_t>(layerBytes),
                  pixels.begin() + static_cast<std::ptrdiff_t>(layerBytes * layer));
    }

    return pixels;
}

GPU::Texture makeMaterialMapArray(GPU::Device& device,
                                  const Model& model,
                                  const MaterialMapLayout& layout)
{
    auto desc = GPU::TextureDescriptor {};
    desc.width = layout.width;
    desc.height = layout.height;
    desc.format = GPU::TextureFormat::RGBA8Unorm;
    desc.kind = GPU::TextureType::TwoDArray;
    desc.arrayLength = layout.textures.size();
    desc.mipmapped = true;
    auto pixels = materialMapPixels(model, layout);
    return device.makeTexture(desc, pixels.data());
}

GPU::Texture makeFallbackMaterialMapArray(GPU::Device& device)
{
    auto desc = GPU::TextureDescriptor {};
    desc.width = 1;
    desc.height = 1;
    desc.format = GPU::TextureFormat::RGBA8Unorm;
    desc.kind = GPU::TextureType::TwoDArray;
    desc.arrayLength = 1;
    const auto pixel = Array<std::uint8_t, 4> {255, 255, 255, 255};
    return device.makeTexture(desc, pixel.data());
}
} // namespace BlenderSupport::Render
