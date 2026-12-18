#include "Tracer.h"

#include "ComputeTracer.h"

namespace EACPModels::Blocks
{
std::int64_t traceResultBytes(TraceQuery query, int count)
{
    auto perRay = query == TraceQuery::ClosestHit ? sizeof(TraceHit) : sizeof(float);
    return static_cast<std::int64_t>(perRay) * count;
}

bool isTraceBackendSupported(TraceBackend backend)
{
    if (!GPU::Device::shared().isValid())
        return false;

    return backend == TraceBackend::Compute;
}

TraceBackend preferredTraceBackend()
{
    if (isTraceBackendSupported(TraceBackend::RayQuery))
        return TraceBackend::RayQuery;

    return TraceBackend::Compute;
}

OwningPointer<Tracer> makeTracer(TraceBackend backend)
{
    if (!isTraceBackendSupported(backend))
        return {};

    return makeOwned<ComputeTracer>();
}
} // namespace EACPModels::Blocks
