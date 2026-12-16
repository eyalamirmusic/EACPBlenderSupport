#pragma once

#include "../Common.h"

#include <cstdint>
#include <optional>

namespace BlenderSupport
{
// Linear RGB radiance, row 0 at the top, three floats per texel.
struct HdrImage
{
    int width = 0;
    int height = 0;
    Vector<float> rgb;

    static HdrImage filled(int width, int height, const Vec3& value);

    bool isValid() const;
    Vec3 at(int x, int y) const;
    void set(int x, int y, const Vec3& value);
};

// Radiance RGBE, as stb_image reads it: mantissa * 2^(exponent - 136).
Vec3 decodeRgbe(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t e);
Array<std::uint8_t, 4> encodeRgbe(const Vec3& value);

std::optional<HdrImage> decodeHdr(Span<const std::uint8_t> encoded);
std::optional<HdrImage> loadHdr(const FilePath& path);

// A flat (not run-length encoded) Radiance file, for tests and tools.
Vector<std::uint8_t> encodeHdr(const HdrImage& image);
} // namespace BlenderSupport
