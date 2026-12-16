#pragma once

#include "../Model/Texture.h"

#include <optional>
#include <span>

namespace BlenderSupport
{
// Keep encoded colour values intact. A material may use one image in both
// colour and data slots, so the renderer chooses sRGB per use.
std::optional<ImageData> decodeRgba8(std::span<const std::uint8_t> encoded);
} // namespace BlenderSupport
