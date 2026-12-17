#include "GpuMesh.h"

#include <cstdint>
#include <limits>

namespace BlenderSupport::Blocks
{
namespace
{
bool fitsSixteenBitIndices(int vertexCount)
{
    return vertexCount <= std::numeric_limits<std::uint16_t>::max();
}

GPU::Buffer makeIndexBuffer(Span<const std::uint32_t> indices, bool sixteenBit)
{
    auto& device = GPU::Device::shared();
    auto count = static_cast<std::int64_t>(indices.size());

    if (!sixteenBit)
        return device.makeBuffer(
            indices.data(),
            count * static_cast<std::int64_t>(sizeof(std::uint32_t)),
            GPU::BufferUsage::Index);

    auto narrow = Vector<std::uint16_t> {};
    narrow.reserve(indices.size());

    for (auto index: indices)
        narrow.add(static_cast<std::uint16_t>(index));

    // Padded to whole four-byte words, which WebGPU sizes buffers in; the pad
    // is past indexCount and never read.
    if (narrow.size() % 2 != 0)
        narrow.add(0);

    auto bytes = static_cast<std::int64_t>(narrow.size())
                 * static_cast<std::int64_t>(sizeof(std::uint16_t));
    return device.makeBuffer(narrow.data(), bytes, GPU::BufferUsage::Index);
}
} // namespace

GpuMesh uploadMeshBytes(const void* vertices,
                        int vertexStride,
                        int vertexCount,
                        Span<const std::uint32_t> indices,
                        const Bounds& bounds)
{
    auto mesh = GpuMesh {};
    mesh.vertexStride = vertexStride;
    mesh.vertexCount = vertexCount;
    mesh.bounds = bounds;
    mesh.boundingSphere = boundingSphereOf(bounds);

    if (vertexCount == 0 || indices.empty())
        return mesh;

    auto sixteenBit = fitsSixteenBitIndices(vertexCount);
    auto vertexBytes = static_cast<std::int64_t>(vertexStride) * vertexCount;
    mesh.vertices = GPU::Device::shared().makeBuffer(vertices, vertexBytes);
    mesh.indices = makeIndexBuffer(indices, sixteenBit);
    mesh.indexFormat =
        sixteenBit ? GPU::IndexFormat::UInt16 : GPU::IndexFormat::UInt32;
    mesh.indexCount = static_cast<int>(indices.size());
    return mesh;
}

Vector<BoundingSphere> boundingSpheresOf(Span<const GpuMesh> meshes)
{
    auto spheres = Vector<BoundingSphere> {};
    spheres.reserve(static_cast<int>(meshes.size()));

    for (const auto& mesh: meshes)
        spheres.add(mesh.boundingSphere);

    return spheres;
}
} // namespace BlenderSupport::Blocks
