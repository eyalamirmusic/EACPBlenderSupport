#include "ImageTextures.h"

#include <EACPModels/Textures/BlockCompression.h>

namespace EACPModels::Blocks
{
namespace
{
GPU::TextureFormat linearBlockFormat(BlockFormat format)
{
    switch (format)
    {
        case BlockFormat::BC1:
            return GPU::TextureFormat::BC1RGBA;
        case BlockFormat::BC2:
            return GPU::TextureFormat::BC2RGBA;
        case BlockFormat::BC3:
            return GPU::TextureFormat::BC3RGBA;
        case BlockFormat::BC4:
            return GPU::TextureFormat::BC4RUnorm;
        case BlockFormat::BC4Signed:
            return GPU::TextureFormat::BC4RSnorm;
        case BlockFormat::BC5:
            return GPU::TextureFormat::BC5RGUnorm;
        case BlockFormat::BC5Signed:
            return GPU::TextureFormat::BC5RGSnorm;
        case BlockFormat::BC6H:
            return GPU::TextureFormat::BC6HRGBUfloat;
        case BlockFormat::BC7:
            return GPU::TextureFormat::BC7RGBA;
    }

    return GPU::TextureFormat::BC7RGBA;
}

GPU::TextureFormat rgba8Format(bool srgb)
{
    return srgb ? GPU::TextureFormat::RGBA8UnormSrgb
                : GPU::TextureFormat::RGBA8Unorm;
}

GPU::Texture makeBlockTexture(GPU::Device& device, const ImageData& image, bool srgb)
{
    const auto& blocks = *image.compressed;
    auto desc = GPU::TextureDescriptor {};
    desc.width = image.width;
    desc.height = image.height;
    desc.format = textureFormatFor(blocks.format, srgb);
    desc.mipLevels = blocks.levelCount;
    return device.makeTexture(desc, blocks.blocks.data());
}

// Each level decoded, packed level 0 first, as TextureDescriptor::mipLevels
// takes them.
GPU::Texture
    makeDecodedChainTexture(GPU::Device& device, const ImageData& image, bool srgb)
{
    const auto& blocks = *image.compressed;
    auto pixels = Vector<std::uint8_t> {};

    for (int level = 0; level < blocks.levelCount; ++level)
    {
        auto decoded = decodeLevel(blocks, image.width, image.height, level);
        if (!decoded)
            return device.makeTexture(GPU::TextureDescriptor {}, nullptr);

        auto& packed = pixels.getVector();
        packed.insert(packed.end(), decoded->begin(), decoded->end());
    }

    auto desc = GPU::TextureDescriptor {};
    desc.width = image.width;
    desc.height = image.height;
    desc.format = rgba8Format(srgb);
    desc.mipLevels = blocks.levelCount;
    return device.makeTexture(desc, pixels.data());
}

GPU::Texture
    makeMipmappedTexture(GPU::Device& device, const ImageData& image, bool srgb)
{
    auto pixels = rgbaPixels(image);
    auto desc = GPU::TextureDescriptor {};
    desc.width = image.width;
    desc.height = image.height;
    desc.format = rgba8Format(srgb);
    desc.mipmapped = true;
    return device.makeTexture(desc, pixels.data());
}
} // namespace

GPU::SamplerDescriptor withAnisotropy(GPU::SamplerDescriptor descriptor,
                                      int anisotropy)
{
    if (descriptor.isFullyLinear())
        descriptor.maxAnisotropy = anisotropy;

    return descriptor;
}

GPU::SamplerDescriptor materialSamplerDescriptor()
{
    auto desc = GPU::SamplerDescriptor {};
    desc.addressU = GPU::SamplerAddressMode::Repeat;
    desc.addressV = GPU::SamplerAddressMode::Repeat;
    desc.addressW = GPU::SamplerAddressMode::Repeat;
    desc.minFilter = GPU::SamplerFilter::Linear;
    desc.magFilter = GPU::SamplerFilter::Linear;
    desc.mipFilter = GPU::SamplerMipFilter::Linear;
    return withAnisotropy(desc);
}

GPU::TextureFormat textureFormatFor(BlockFormat format, bool srgb)
{
    auto linear = linearBlockFormat(format);
    return srgb ? GPU::srgbFormatFor(linear) : linear;
}

bool isBlockAligned(int width, int height)
{
    return width > 0 && height > 0 && width % blockSize == 0
           && height % blockSize == 0;
}

bool canSampleBlocks(const GPU::Device& device, const ImageData& image)
{
    return image.compressed && hasPixels(image)
           && isBlockAligned(image.width, image.height)
           && device.supportsBlockCompression();
}

GPU::Texture makeImageTexture(GPU::Device& device, const ImageData& image, bool srgb)
{
    if (!hasPixels(image))
        return device.makeTexture(GPU::TextureDescriptor {}, nullptr);

    if (canSampleBlocks(device, image))
        return makeBlockTexture(device, image, srgb);

    if (image.compressed && image.compressed->levelCount > 1)
        return makeDecodedChainTexture(device, image, srgb);

    return makeMipmappedTexture(device, image, srgb);
}
} // namespace EACPModels::Blocks
