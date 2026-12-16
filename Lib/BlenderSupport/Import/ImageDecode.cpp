#include "ImageDecode.h"

#include <limits>
#include <memory>

// Keep the loader's decoder local to this file. eacp-graphics also defines stbi_*.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_HDR
#include <stb_image.h>

namespace BlenderSupport
{
std::optional<ImageData> decodeRgba8(std::span<const std::uint8_t> encoded)
{
    if (encoded.empty() || encoded.size() > std::numeric_limits<int>::max())
        return std::nullopt;

    ImageData image;
    auto length = static_cast<int>(encoded.size());
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels {
        stbi_load_from_memory(encoded.data(), length, &image.width, &image.height,
                              nullptr, STBI_rgb_alpha),
        stbi_image_free};
    if (!pixels)
        return std::nullopt;

    auto bytes = static_cast<std::size_t>(image.width) * image.height * 4;
    image.rgba.assign(pixels.get(), pixels.get() + bytes);
    return image;
}
} // namespace BlenderSupport
