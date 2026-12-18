#pragma once

#include "SceneBvh.h"

#include <cstdint>

// The compute back end's traversal: one thread per ray, walking the top
// level and then each instance's bottom level with a stack of
// traceStackSize entries each, reading SceneBvh's records. Inside WebGPU's
// default limits: five storage buffers, the stock 64-thread group, no
// workgroup memory. A ray reads two float4 records from rays; the closest-hit
// kernel writes two to results (a TraceHit), the any-hit kernel one float
// (1 visible, 0 blocked).
namespace EACPModels::Blocks
{
// The root a scene with nothing to hit gives the kernels: every ray misses.
inline constexpr std::uint32_t noTraceRoot = 0xffffffffu;

template <TraceQuery query>
struct ComputeTraceKernel final : GPU::ComputeProgram
{
    ComputeTraceKernel() { compile(); }

    void define() override;

    GPU::Uniform<GPU::InputBuffer> rays;
    GPU::Uniform<GPU::InputBuffer> nodes;
    GPU::Uniform<GPU::InputBuffer> triangles;
    GPU::Uniform<GPU::InputBuffer> instances;
    GPU::Uniform<GPU::OutputBuffer> results;
    GPU::Uniform<GPU::UInt> topLevelRoot;
    GPU::Uniform<GPU::UInt> rayMask;

    EACP_SHADER(rays, nodes, triangles, instances, results, topLevelRoot, rayMask)
};

using ClosestHitKernel = ComputeTraceKernel<TraceQuery::ClosestHit>;
using AnyHitKernel = ComputeTraceKernel<TraceQuery::AnyHit>;

extern template struct ComputeTraceKernel<TraceQuery::ClosestHit>;
extern template struct ComputeTraceKernel<TraceQuery::AnyHit>;
} // namespace EACPModels::Blocks
