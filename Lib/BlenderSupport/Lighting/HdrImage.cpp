#include "HdrImage.h"
#include "../Import/OwnedResource.h"

#include <eacp/Core/Utils/Files.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

// A private copy of the decoder holding only the Radiance reader. ImageDecode.cpp
// keeps its own, and eacp-graphics defines the public stbi_* symbols.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_HDR
#include <stb_image.h>

namespace BlenderSupport
{
namespace Files = eacp::Files;

HdrImage HdrImage::filled(int width, int height, const Vec3& value)
{
    auto image = HdrImage {};
    image.width = width;
    image.height = height;
    image.rgb.resize(width * height * 3);

    for (auto y = 0; y < height; ++y)
        for (auto x = 0; x < width; ++x)
            image.set(x, y, value);

    return image;
}

bool HdrImage::isValid() const
{
    return width > 0 && height > 0 && rgb.size() == width * height * 3;
}

Vec3 HdrImage::at(int x, int y) const
{
    auto index = (y * width + x) * 3;
    return {rgb[index], rgb[index + 1], rgb[index + 2]};
}

void HdrImage::set(int x, int y, const Vec3& value)
{
    auto index = (y * width + x) * 3;
    rgb[index] = value.x;
    rgb[index + 1] = value.y;
    rgb[index + 2] = value.z;
}

Vec3 decodeRgbe(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t e)
{
    if (e == 0)
        return {};

    auto scale = std::ldexp(1.f, static_cast<int>(e) - (128 + 8));
    return {r * scale, g * scale, b * scale};
}

Array<std::uint8_t, 4> encodeRgbe(const Vec3& value)
{
    auto largest = std::max({value.x, value.y, value.z});

    if (!(largest > 1e-32f))
        return {0, 0, 0, 0};

    auto exponent = 0;
    auto mantissa = std::frexp(largest, &exponent);
    auto scale = mantissa * 256.f / largest;

    auto channel = [scale](float component)
    {
        auto scaled = std::max(component, 0.f) * scale;
        return static_cast<std::uint8_t>(std::min(scaled, 255.f));
    };

    return {channel(value.x),
            channel(value.y),
            channel(value.z),
            static_cast<std::uint8_t>(exponent + 128)};
}

std::optional<HdrImage> decodeHdr(Span<const std::uint8_t> encoded)
{
    if (encoded.empty() || encoded.getSize() > std::numeric_limits<int>::max())
        return std::nullopt;

    auto length = static_cast<int>(encoded.getSize());

    if (!stbi_is_hdr_from_memory(encoded.data(), length))
        return std::nullopt;

    auto image = HdrImage {};
    auto pixels = makeOwned<Detail::OwnedResource<float, stbi_image_free>>();
    pixels->value = stbi_loadf_from_memory(
        encoded.data(), length, &image.width, &image.height, nullptr, STBI_rgb);

    if (!pixels->value)
        return std::nullopt;

    auto count = static_cast<std::size_t>(image.width) * image.height * 3;
    image.rgb.assign(pixels->value, pixels->value + count);
    return image;
}

std::optional<HdrImage> loadHdr(const FilePath& path)
{
    if (!Files::isFile(path))
        return std::nullopt;

    auto bytes = Files::readFile(path);
    auto data = reinterpret_cast<const std::uint8_t*>(bytes.data());
    return decodeHdr(Span<const std::uint8_t> {data, bytes.size()});
}

Vector<std::uint8_t> encodeHdr(const HdrImage& image)
{
    auto header = std::string {"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y "}
                  + std::to_string(image.height) + " +X "
                  + std::to_string(image.width) + "\n";

    auto bytes = Vector<std::uint8_t> {};
    bytes.assign(header.begin(), header.end());

    if (!image.isValid())
        return bytes;

    bytes.reserve(bytes.size() + image.width * image.height * 4);

    for (auto y = 0; y < image.height; ++y)
        for (auto x = 0; x < image.width; ++x)
            for (auto byte: encodeRgbe(image.at(x, y)))
                bytes.add(byte);

    return bytes;
}
} // namespace BlenderSupport
