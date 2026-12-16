#include <BlenderSupport/Import/ImageDecode.h>

#include <NanoTest/NanoTest.h>

using namespace nano;
using namespace BlenderSupport;

// One RGBA pixel with partial alpha, no colour profile.
constexpr std::uint8_t png[] {
    137, 80, 78,  71,  13,  10,  26, 10, 0,  0,  0,   13,  73, 72,
    68,  82, 0,   0,   0,   1,   0,  0,  0,  1,  8,   6,   0,  0,
    0,   31, 21,  196, 137, 0,   0,  0,  13, 73, 68,  65,  84, 120,
    156, 99, 184, 153, 170, 208, 0,  0,  5,  88, 1,   223, 51, 188,
    104, 32, 0,   0,   0,   0,   73, 69, 78, 68, 174, 66,  96, 130,
};

auto tDecodePixel = test("ImageDecode/straightAlpha") = []
{
    auto image = decodeRgba8(png);
    check(image.has_value());
    if (image)
    {
        check(image->width == 1 && image->height == 1);
        check(image->rgba == Vector<std::uint8_t> {217, 101, 32, 128});
    }
};

auto tInvalidImage = test("ImageDecode/emptyAndTruncated") = []
{
    check(!decodeRgba8({}));
    check(!decodeRgba8(Span {png}.first(40)));
};
