#pragma once

#include "TraceTypes.h"

#include <cstdint>

// The trace interface: geometry in, then rays in and hits out, recorded into
// a compute pass the caller opened. What comes before (writing the rays) and
// after (shading the hits, denoising, compositing) is shared by every back
// end; only this step differs, and the caller picks which back end runs it:
//
//   auto tracer = makeTracer(preferredTraceBackend());
//   tracer->setScene(scene);                  // and updateInstances each frame
//   auto pass = frame.beginCompute();
//   rayKernel.write(pass, rays);              // a TraceRay per pixel
//   tracer->trace(pass, TraceQuery::ClosestHit, {&rays, count}, hits);
//   shadeKernel.read(pass, hits);             // a TraceHit per ray
//
// The pass must be Serial (the default), so each dispatch sees the writes of
// the ones before it.
namespace EACPModels::Blocks
{
// count TraceRay records at the start of buffer (a Storage buffer).
struct TraceRays
{
    const GPU::Buffer* buffer = nullptr;
    int count = 0;
};

// What a trace of count rays writes: count TraceHits for ClosestHit, count
// floats for AnyHit.
std::int64_t traceResultBytes(TraceQuery query, int count);

class Tracer
{
public:
    virtual ~Tracer() = default;

    virtual TraceBackend backend() const = 0;

    // Builds what the back end traces against, replacing what was there.
    virtual bool setScene(const TraceScene& scene) = 0;

    // The same instances, moved or with new ids or masks: refitted, not
    // rebuilt. False when they are not the same instances; setScene then.
    virtual bool updateInstances(Span<const TraceInstance> instances) = 0;

    // A mesh's vertices moved: refitted, not rebuilt.
    virtual bool updateMeshPositions(int mesh, Span<const Vec3> positions) = 0;

    // Whether a trace would run: the kernels or pipelines built and a scene
    // set.
    virtual bool isReady() const = 0;

    // Records the query over the rays into the pass, writing results (at least
    // traceResultBytes(query, rays.count) of a Storage buffer).
    virtual void trace(GPU::ComputePass& pass,
                       TraceQuery query,
                       const TraceRays& rays,
                       const GPU::Buffer& results,
                       const TraceOptions& options = {}) = 0;
};

// Whether a back end can run on GPU::Device::shared(): Compute wherever there
// is a device, RayQuery nowhere yet (eacp has no ray query).
bool isTraceBackendSupported(TraceBackend backend);

// The best back end the device runs: RayQuery once it is supported, Compute
// otherwise.
TraceBackend preferredTraceBackend();

// A tracer for the back end, or null when it is not supported.
OwningPointer<Tracer> makeTracer(TraceBackend backend = preferredTraceBackend());
} // namespace EACPModels::Blocks
