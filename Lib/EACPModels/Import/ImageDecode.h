#pragma once

#include "../Model/Texture.h"

#include <optional>

namespace EACPModels
{
// Keep encoded colour values intact. A material may use one image in both
// colour and data slots, so the renderer chooses sRGB per use.
std::optional<ImageData> decodeRgba8(Span<const std::uint8_t> encoded);
} // namespace EACPModels
