#include "ComputeTracer.h"

#include <algorithm>

namespace EACPModels::Blocks
{
namespace
{
constexpr auto recordBytes = static_cast<std::int64_t>(sizeof(Vec4));

// WebGPU's default limit of 65535 groups per dimension, at the stock 64
// threads a group: more rays than this go in several dispatches, each binding
// its slice of the buffers at an offset that is a multiple of 256 bytes.
constexpr auto maxRaysPerDispatch = 65535 * 64;

GPU::Buffer storageOf(const Vector<Vec4>& records)
{
    if (records.empty())
        return GPU::Device::shared().makeBuffer(Vector<Vec4> {Vec4 {}},
                                                GPU::BufferUsage::Storage);

    return GPU::Device::shared().makeBuffer(records, GPU::BufferUsage::Storage);
}

bool valid(const std::optional<GPU::Buffer>& buffer)
{
    return buffer.has_value() && buffer->isValid();
}
} // namespace

ComputeTracer::ComputeTracer() = default;
ComputeTracer::~ComputeTracer() = default;

bool ComputeTracer::prepareKernels()
{
    if (!closestHit)
    {
        closestHit = makeOwned<ClosestHitKernel>();
        closestHit->prepare();
        anyHit = makeOwned<AnyHitKernel>();
        anyHit->prepare();
    }

    return closestHit->isValid() && anyHit->isValid();
}

bool ComputeTracer::setScene(const TraceScene& scene)
{
    sceneBvh.build(scene);
    uploadAll();
    hasScene = valid(nodes) && valid(triangles) && valid(instances);
    return hasScene;
}

bool ComputeTracer::updateInstances(Span<const TraceInstance> updated)
{
    if (!hasScene || !sceneBvh.updateInstances(updated))
        return false;

    uploadTopLevel();
    return true;
}

bool ComputeTracer::updateMeshPositions(int mesh, Span<const Vec3> positions)
{
    if (!hasScene || !sceneBvh.updateMeshPositions(mesh, positions))
        return false;

    uploadAll();
    return true;
}

bool ComputeTracer::isReady() const
{
    return hasScene && closestHit && closestHit->isValid() && anyHit->isValid();
}

void ComputeTracer::uploadAll()
{
    nodes = storageOf(sceneBvh.nodeRecords());
    triangles = storageOf(sceneBvh.triangleRecords());
    instances = storageOf(sceneBvh.instanceRecords());
}

void ComputeTracer::uploadTopLevel()
{
    auto root = sceneBvh.topLevelRoot();

    if (root < 0)
        return;

    const auto& records = sceneBvh.nodeRecords();
    auto first = root * 2;
    nodes->update(records.data() + first,
                  sceneBvh.topLevelNodeCount() * 2 * recordBytes,
                  first * recordBytes);

    const auto& placed = sceneBvh.instanceRecords();
    instances->update(placed.data(), placed.size() * recordBytes);
}

void ComputeTracer::trace(GPU::ComputePass& pass,
                          TraceQuery query,
                          const TraceRays& rays,
                          const GPU::Buffer& results,
                          const TraceOptions& options)
{
    if (!hasScene || rays.buffer == nullptr || rays.count <= 0 || !prepareKernels())
        return;

    for (int first = 0; first < rays.count; first += maxRaysPerDispatch)
    {
        auto count = std::min(maxRaysPerDispatch, rays.count - first);
        auto rayBytes = static_cast<std::int64_t>(sizeof(TraceRay));
        auto resultBytes = traceResultBytes(query, 1);
        auto rayRange =
            GPU::BufferRange {rays.buffer, first * rayBytes, count * rayBytes};
        auto resultRange =
            GPU::BufferRange {&results, first * resultBytes, count * resultBytes};

        if (query == TraceQuery::ClosestHit)
            dispatchChunk(pass, *closestHit, rayRange, resultRange, count, options);
        else
            dispatchChunk(pass, *anyHit, rayRange, resultRange, count, options);
    }
}

template <typename Kernel>
void ComputeTracer::dispatchChunk(GPU::ComputePass& pass,
                                  Kernel& kernel,
                                  const GPU::BufferRange& rays,
                                  const GPU::BufferRange& results,
                                  int count,
                                  const TraceOptions& options)
{
    auto root = sceneBvh.topLevelRoot();
    kernel.rays = rays;
    kernel.nodes = *nodes;
    kernel.triangles = *triangles;
    kernel.instances = *instances;
    kernel.results = results;
    kernel.topLevelRoot = root < 0 ? noTraceRoot : static_cast<std::uint32_t>(root);
    kernel.rayMask = options.mask;
    pass.dispatch(kernel, count);
}
} // namespace EACPModels::Blocks
