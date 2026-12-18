#pragma once

#include "ComputeTraceKernels.h"
#include "SceneBvh.h"
#include "Tracer.h"

#include <optional>

// The compute back end: SceneBvh built on the CPU and uploaded to three
// storage buffers, traced by ComputeTraceKernel. Moving instances refits the
// top level on the CPU and rewrites only its nodes and the instance records.
namespace EACPModels::Blocks
{
class ComputeTracer final : public Tracer
{
public:
    ComputeTracer();
    ~ComputeTracer() override;

    TraceBackend backend() const override { return TraceBackend::Compute; }

    bool setScene(const TraceScene& scene) override;
    bool updateInstances(Span<const TraceInstance> instances) override;
    bool updateMeshPositions(int mesh, Span<const Vec3> positions) override;
    bool isReady() const override;

    void trace(GPU::ComputePass& pass,
               TraceQuery query,
               const TraceRays& rays,
               const GPU::Buffer& results,
               const TraceOptions& options = {}) override;

    // The structure as built, for a CPU reference walk.
    const SceneBvh& bvh() const { return sceneBvh; }

private:
    bool prepareKernels();
    void uploadAll();
    void uploadTopLevel();

    template <typename Kernel>
    void dispatchChunk(GPU::ComputePass& pass,
                       Kernel& kernel,
                       const GPU::BufferRange& rays,
                       const GPU::BufferRange& results,
                       int count,
                       const TraceOptions& options);

    SceneBvh sceneBvh;
    bool hasScene = false;
    OwningPointer<ClosestHitKernel> closestHit;
    OwningPointer<AnyHitKernel> anyHit;
    std::optional<GPU::Buffer> nodes;
    std::optional<GPU::Buffer> triangles;
    std::optional<GPU::Buffer> instances;
};
} // namespace EACPModels::Blocks
