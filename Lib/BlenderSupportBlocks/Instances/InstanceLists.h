#pragma once

#include "../Culling/Frustum.h"
#include "InstanceTransform.h"

#include <type_traits>

namespace BlenderSupport::Blocks
{
// For a game whose shaders read nothing per instance but the transform.
struct NoInstanceAttributes final
{
};

// The largest of the model matrix's three axis scales: how much an instance
// grows its mesh's bounding sphere.
float largestAxisScaleOf(const InstanceTransform& transform);

// This frame's instances of each mesh, rebuilt by the game every frame:
// clear(), then add() each instance under the index of the mesh it draws.
// Attributes is the game's per-instance struct, read by its shaders at
// instanceAttributesSlot; its size must be a multiple of four bytes, which
// every vertex-buffer offset has to be.
template <typename Attributes = NoInstanceAttributes>
class InstanceLists final
{
public:
    static constexpr bool hasAttributes =
        !std::is_same_v<Attributes, NoInstanceAttributes>;

    static_assert(std::is_trivially_copyable_v<Attributes>);
    static_assert(!hasAttributes || sizeof(Attributes) % 4 == 0,
                  "an instance struct is bound at offsets of whole instances, "
                  "which have to be multiples of four bytes");

    struct MeshInstances final
    {
        void clear()
        {
            transforms.clear();
            boundingScales.clear();
            attributes.clear();
        }

        Vector<InstanceTransform> transforms;
        Vector<float> boundingScales;
        Vector<Attributes> attributes;
    };

    explicit InstanceLists(int numMeshes = 0) { setNumMeshes(numMeshes); }

    void setNumMeshes(int numMeshes) { meshes.resize(numMeshes); }
    int getNumMeshes() const { return meshes.size(); }

    void clear()
    {
        for (auto& mesh: meshes)
            mesh.clear();
    }

    void add(int mesh,
             const InstanceTransform& transform,
             const Attributes& attributes = {})
    {
        auto& list = meshes[mesh];
        list.transforms.add(transform);
        list.boundingScales.add(largestAxisScaleOf(transform));

        if constexpr (hasAttributes)
            list.attributes.add(attributes);
    }

    void add(int mesh, const Mat4& model, const Attributes& attributes = {})
    {
        add(mesh, InstanceTransform::from(model), attributes);
    }

    const MeshInstances& instancesOf(int mesh) const { return meshes[mesh]; }

    int getNumInstances(int mesh) const { return meshes[mesh].transforms.size(); }

    int getTotalInstances() const
    {
        auto total = 0;

        for (const auto& mesh: meshes)
            total += mesh.transforms.size();

        return total;
    }

private:
    Vector<MeshInstances> meshes;
};

// A mesh's share of one pass's instance streams: count instances from first.
struct InstanceRun final
{
    bool operator==(const InstanceRun&) const = default;

    int mesh = 0;
    int first = 0;
    int count = 0;
};

enum class InstanceData
{
    // The transforms alone: what a shadow caster reads.
    TransformsOnly,
    TransformsAndAttributes
};

// One pass's instances, every mesh's packed one after another, with the run
// each mesh draws.
template <typename Attributes>
struct GatheredInstances final
{
    void clear()
    {
        transforms.clear();
        attributes.clear();
        runs.clear();
        numCulled = 0;
    }

    Vector<InstanceTransform> transforms;
    Vector<Attributes> attributes;
    Vector<InstanceRun> runs;
    int numCulled = 0;
};

// Whether an instance's bounding sphere (its mesh's, moved by its transform)
// is inside the frustum.
bool isInstanceInFrustum(const Frustum& frustum,
                         const BoundingSphere& meshSphere,
                         const InstanceTransform& transform,
                         float boundingScale);

// Packs what each mesh draws this pass into `gathered` (cleared first, its
// storage reused): every instance, or with cullWith those whose sphere is in
// that frustum. Meshes with nothing left get no run. meshSpheres holds a
// sphere per mesh, as boundingSpheresOf gives.
template <typename Attributes>
void gatherVisibleInstances(const InstanceLists<Attributes>& lists,
                            Span<const BoundingSphere> meshSpheres,
                            const Frustum* cullWith,
                            InstanceData data,
                            GatheredInstances<Attributes>& gathered)
{
    gathered.clear();
    auto withAttributes = InstanceLists<Attributes>::hasAttributes
                          && data == InstanceData::TransformsAndAttributes;

    for (int mesh = 0; mesh < lists.getNumMeshes(); ++mesh)
    {
        const auto& instances = lists.instancesOf(mesh);
        auto first = gathered.transforms.size();

        for (int index = 0; index < instances.transforms.size(); ++index)
        {
            const auto& transform = instances.transforms[index];

            if (cullWith != nullptr
                && !isInstanceInFrustum(*cullWith,
                                        meshSpheres[mesh],
                                        transform,
                                        instances.boundingScales[index]))
            {
                ++gathered.numCulled;
                continue;
            }

            gathered.transforms.add(transform);

            if (withAttributes)
                gathered.attributes.add(instances.attributes[index]);
        }

        auto count = gathered.transforms.size() - first;

        if (count > 0)
            gathered.runs.add({mesh, first, count});
    }
}
} // namespace BlenderSupport::Blocks
