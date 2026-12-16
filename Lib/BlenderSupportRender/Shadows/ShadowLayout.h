#pragma once

#include <BlenderSupport/Shadows/ShadowMaths.h>

namespace BlenderSupport::Render::ShadowRecords
{
// The per-frame shadow buffer PbrShader reads, in float4 records:
//   header              (cascade count, normal offset in texels,
//                        cascade filter step in uv, spot filter step in uv)
//   cameraForward       the view direction in xyz, the cascades' depth axis
//   cascadeFarDistances where each cascade's slice ends; unused ones huge
//   cascadeTexelSizes   each cascade's texel in world units
//   cascadeMatrices     4 columns per cascade
//   spotMatrices        4 columns per spot layer
//   spotTexelFactors    per spot layer, 2 tan(fov / 2) / map size: a texel's
//                       world size per unit of distance from the light
//   pointParameters     (near, far, 2 / map size, filter step in texels)
//   lightSlots          one per light: (ShadowKind, layer)
inline constexpr unsigned header = 0;
inline constexpr unsigned cameraForward = 1;
inline constexpr unsigned cascadeFarDistances = 2;
inline constexpr unsigned cascadeTexelSizes = 3;
inline constexpr unsigned cascadeMatrices = 4;
inline constexpr unsigned spotMatrices = cascadeMatrices + 4 * maxShadowCascades;
inline constexpr unsigned spotTexelFactors = spotMatrices + 4 * maxSpotShadows;
inline constexpr unsigned pointParameters = spotTexelFactors + 1;
inline constexpr unsigned lightSlots = pointParameters + 1;

static_assert(maxShadowCascades == 4 && maxSpotShadows == 4,
              "the per-cascade and per-layer records hold four values");

inline constexpr float unusedCascadeDistance = 3.0e38f;
} // namespace BlenderSupport::Render::ShadowRecords
