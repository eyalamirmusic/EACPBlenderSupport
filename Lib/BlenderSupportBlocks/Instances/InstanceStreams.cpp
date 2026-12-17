#include "InstanceStreams.h"

namespace BlenderSupport::Blocks
{
namespace
{
GPU::BufferRange
    sliceOf(const GPU::BufferRange& range, int first, int count, int stride)
{
    auto slice = range;
    slice.offset += static_cast<std::int64_t>(first) * stride;
    slice.bytes = static_cast<std::int64_t>(count) * stride;
    return slice;
}
} // namespace

const GpuMesh* findFirstDrawnMesh(Span<const GpuMesh> meshes,
                                  const PreparedInstances& prepared)
{
    for (const auto& run: prepared.runs)
        if (meshes[run.mesh].isValid())
            return &meshes[run.mesh];

    return nullptr;
}

bool readsInstanceAttributes(const GPU::VertexLayout& layout)
{
    return layout.buffers.size() > instanceAttributesSlot
           && layout.buffers[instanceAttributesSlot].stride > 0;
}

void drawPreparedRuns(GPU::RenderPass& pass,
                      Span<const GpuMesh> meshes,
                      const PreparedInstances& prepared,
                      bool bindAttributes)
{
    constexpr auto transformStride = static_cast<int>(sizeof(InstanceTransform));
    auto withAttributes = bindAttributes && prepared.attributes.isValid();

    for (const auto& run: prepared.runs)
    {
        const auto& mesh = meshes[run.mesh];

        if (!mesh.isValid())
            continue;

        pass.setVertexBuffer(*mesh.vertices, 0);
        pass.setVertexBuffer(
            sliceOf(prepared.transforms, run.first, run.count, transformStride),
            instanceTransformSlot);

        if (withAttributes)
            pass.setVertexBuffer(sliceOf(prepared.attributes,
                                         run.first,
                                         run.count,
                                         prepared.attributeStride),
                                 instanceAttributesSlot);

        pass.drawIndexedInstanced(
            *mesh.indices, mesh.indexCount, run.count, mesh.indexFormat);
    }
}
} // namespace BlenderSupport::Blocks
