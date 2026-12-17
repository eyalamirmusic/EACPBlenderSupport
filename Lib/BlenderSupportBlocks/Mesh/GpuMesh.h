#pragma once

#include "../Culling/Frustum.h"
#include "MeshVertices.h"

#include <optional>

namespace BlenderSupport::Blocks
{
// One mesh's buffers on the GPU, in whatever vertex layout it was uploaded
// with (vertexStride says which), with what culling needs to know of it.
// Indices go up as 16 bits when every vertex fits, 32 otherwise. An empty
// mesh has no buffers and draws nothing.
struct GpuMesh final
{
    bool isValid() const
    {
        return indexCount > 0 && vertices.has_value() && vertices->isValid()
               && indices.has_value();
    }

    std::optional<GPU::Buffer> vertices;
    std::optional<GPU::Buffer> indices;
    GPU::IndexFormat indexFormat = GPU::IndexFormat::UInt32;
    int indexCount = 0;
    int vertexCount = 0;
    int vertexStride = 0;

    // In the mesh's own space.
    Bounds bounds;
    BoundingSphere boundingSphere;
};

// The upload of vertexCount vertices of vertexStride bytes each.
GpuMesh uploadMeshBytes(const void* vertices,
                        int vertexStride,
                        int vertexCount,
                        Span<const std::uint32_t> indices,
                        const Bounds& bounds);

template <MeshVertex Vertex>
Bounds boundsOf(const MeshGeometry<Vertex>& geometry)
{
    auto bounds = Bounds {};

    for (const auto& vertex: geometry.vertices)
        bounds.include(vertex.position);

    return bounds;
}

template <MeshVertex Vertex>
GpuMesh uploadMesh(const MeshGeometry<Vertex>& geometry)
{
    return uploadMeshBytes(geometry.vertices.data(),
                           static_cast<int>(sizeof(Vertex)),
                           geometry.vertices.size(),
                           geometry.indices,
                           boundsOf(geometry));
}

template <MeshVertex Vertex>
GpuMesh uploadMesh(const ExtractedMesh& mesh)
{
    return uploadMesh(makeMeshGeometry<Vertex>(mesh));
}

// Every mesh's bounding sphere, in order: what InstanceStreams culls with.
Vector<BoundingSphere> boundingSpheresOf(Span<const GpuMesh> meshes);
} // namespace BlenderSupport::Blocks
