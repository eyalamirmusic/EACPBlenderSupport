#pragma once

#include <EACPModels/Common.h>

namespace EACPModels::Render
{
// One triangle covering the target: (-1, -1), (3, -1), (-1, 3).
struct FullscreenVertex
{
    Vec2 position;
};

constexpr FullscreenVertex fullscreenTriangle[3] = {
    {{-1.f, -1.f}}, {{3.f, -1.f}}, {{-1.f, 3.f}}};
} // namespace EACPModels::Render
