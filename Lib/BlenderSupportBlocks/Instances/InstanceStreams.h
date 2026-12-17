#pragma once

#include "../Mesh/GpuMesh.h"
#include "InstanceLists.h"

#include <cassert>
#include <optional>

namespace BlenderSupport::Blocks
{
// One pass's instances on the GPU: every mesh's transforms (and attributes)
// in one slice of a per-frame arena each, and the run each mesh draws from
// them. Kept by the game from frame to frame so its runs reuse their storage.
struct PreparedInstances final
{
    bool empty() const { return runs.empty(); }

    GPU::BufferRange transforms;
    GPU::BufferRange attributes;
    int attributeStride = 0;
    Vector<InstanceRun> runs;
    int numInstances = 0;
    int numCulled = 0;
};

// Streams a pass's instances to the GPU. Each prepare() costs one cull test
// per instance (none without a frustum), one copy of what survives, and one
// arena write per stream, whatever the number of meshes; nothing is allocated
// once the arenas and scratch lists have grown to the frame's size.
template <typename Attributes = NoInstanceAttributes>
class InstanceStreams final
{
public:
    void prepare(const InstanceLists<Attributes>& lists,
                 Span<const BoundingSphere> meshSpheres,
                 const Frustum* cullWith,
                 InstanceData data,
                 PreparedInstances& prepared)
    {
        gatherVisibleInstances(lists, meshSpheres, cullWith, data, gathered);

        if (!transformStream.has_value())
        {
            transformStream.emplace(GPU::BufferUsage::Vertex);
            attributeStream.emplace(GPU::BufferUsage::Vertex);
        }

        prepared.runs = gathered.runs;
        prepared.numInstances = gathered.transforms.size();
        prepared.numCulled = gathered.numCulled;
        prepared.transforms = transformStream->write(
            gathered.transforms.data(),
            bytesOf(gathered.transforms.size(), sizeof(InstanceTransform)));
        prepared.attributes = {};
        prepared.attributeStride = static_cast<int>(sizeof(Attributes));

        if (!gathered.attributes.empty())
            prepared.attributes = attributeStream->write(
                gathered.attributes.data(),
                bytesOf(gathered.attributes.size(), sizeof(Attributes)));
    }

    const GatheredInstances<Attributes>& lastGathered() const { return gathered; }

private:
    static std::int64_t bytesOf(int count, std::size_t elementSize)
    {
        return static_cast<std::int64_t>(count)
               * static_cast<std::int64_t>(elementSize);
    }

    GatheredInstances<Attributes> gathered;
    std::optional<GPU::StreamingBuffers> transformStream;
    std::optional<GPU::StreamingBuffers> attributeStream;
};

// What drawInstances does once the program is bound: per run, the mesh's
// vertices at slot 0, its slice of the transforms at instanceTransformSlot
// and, when bindAttributes, of the attributes at instanceAttributesSlot,
// then one indexed instanced draw.
void drawPreparedRuns(GPU::RenderPass& pass,
                      Span<const GpuMesh> meshes,
                      const PreparedInstances& prepared,
                      bool bindAttributes);

// Whether a program reads the attribute stream: it pulled an instanceInput
// at instanceAttributesSlot.
bool readsInstanceAttributes(const GPU::VertexLayout& layout);

// The first mesh a run of `prepared` draws that has buffers, or nullptr.
const GpuMesh* findFirstDrawnMesh(Span<const GpuMesh> meshes,
                                  const PreparedInstances& prepared);

// Draws every run of `prepared` with a prepared program, bound once for the
// whole pass section - its pipeline, uniforms, textures and buffers - rather
// than once per mesh. Every mesh must be in the layout the program's
// vertexInputs were pulled from.
template <typename Program>
void drawInstances(GPU::RenderPass& pass,
                   Program& program,
                   Span<const GpuMesh> meshes,
                   const PreparedInstances& prepared)
{
    const auto* first = findFirstDrawnMesh(meshes, prepared);

    if (first == nullptr)
        return;

    assert(first->vertexStride == program.vertexLayout().stride
           && "the mesh's vertex layout is not the one the program reads");

    pass.bind(program, *first->vertices);
    drawPreparedRuns(
        pass, meshes, prepared, readsInstanceAttributes(program.vertexLayout()));
}
} // namespace BlenderSupport::Blocks
