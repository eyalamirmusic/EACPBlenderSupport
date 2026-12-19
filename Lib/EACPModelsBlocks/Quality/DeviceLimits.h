#pragma once

#include "../Common.h"

namespace EACPModels::Blocks
{
// WARP (D3D12's software adapter) on ARM64: its pixel-shader JIT crashes
// (PixelJITProcessor::ExecuteJIT, an access violation or 0xc0000409) once a
// pixel shader makes more than about 27 buffer loads and texture samples, so
// the full PBR shaders cannot be drawn there. Remove once Microsoft fixes WARP.
bool isWarpOnArm64();
} // namespace EACPModels::Blocks
