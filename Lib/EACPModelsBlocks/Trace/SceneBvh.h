#pragma once

#include "Bvh.h"
#include "TraceTypes.h"

// The compute back end's acceleration structure, built on the CPU: one
// bottom-level BVH per mesh and a top-level BVH over the instances, packed
// into the float4 records the trace kernels read. A walk of it on the CPU
// (traceClosest, traceAny) is the same walk the kernels make, so it is the
// reference they are checked against.
//
// The records, all float4 and every index stored as a float:
//  - nodes, two per node: (minimum, first) then (maximum, count). An inner
//    node (count 0) has its children at first and first + 1; a leaf's first is
//    a triangle record for a bottom-level node and an instance record for a
//    top-level one. Every mesh's nodes come first, then the top level's.
//  - triangles, three per triangle, in their tree's leaf order: (v0, the
//    triangle's index in its mesh), (v1 - v0, 0), (v2 - v0, 0).
//  - instances, four per instance, in the top level's leaf order: the three
//    rows of the world-to-object matrix, then (bottom-level root node, id,
//    mask, mesh).
namespace EACPModels::Blocks
{
// How deep a walk's stack goes, on the CPU and in the kernels alike; the
// trees are built no deeper.
inline constexpr int traceStackSize = 32;

class SceneBvh
{
public:
    void build(const TraceScene& scene);

    // New transforms, ids and masks for the instances build() was given, in the
    // same order: the top level is refitted, not rebuilt. False, changing
    // nothing, when the count or a mesh differs; build() again then.
    bool updateInstances(Span<const TraceInstance> instances);

    // A mesh's vertices moved (the same count, the same triangles): its tree
    // and the top level are refitted.
    bool updateMeshPositions(int mesh, Span<const Vec3> positions);

    TraceHit traceClosest(const TraceRay& ray,
                          const TraceOptions& options = {}) const;

    // Whether anything blocks the ray between tMin and tMax.
    bool traceAny(const TraceRay& ray, const TraceOptions& options = {}) const;

    const Vector<Vec4>& nodeRecords() const { return nodes; }
    const Vector<Vec4>& triangleRecords() const { return triangles; }
    const Vector<Vec4>& instanceRecords() const { return instanceData; }

    // The top level's root node, -1 when no instance has any triangle.
    int topLevelRoot() const { return topLevelFirstNode; }

    // Where the top level's nodes start and how many there are: what
    // updateInstances rewrites.
    int topLevelNodeCount() const { return topLevel.nodes.size(); }

    int nodeCount() const { return nodes.size() / 2; }
    int triangleCount() const { return triangles.size() / 3; }
    int instanceCount() const { return instanceData.size() / 4; }

    // The deepest tree, top level and bottom level counted together.
    int depth() const;

    const Bvh& meshTree(int mesh) const { return meshes[mesh].bvh; }
    const Bvh& topLevelTree() const { return topLevel; }

private:
    struct MeshTree
    {
        Bvh bvh;
        TraceMesh mesh;
        int firstNode = 0;
        int firstTriangle = 0;
        Bounds bounds;
    };

    struct Walk;

    void packMeshNodes(const MeshTree& tree);
    void packMeshTriangles(const MeshTree& tree);
    void packTopLevel();
    void refitTopLevel();
    Vector<Bounds> instanceBounds() const;

    template <bool anyHit>
    void walk(const TraceRay& ray, const TraceOptions& options, Walk& state) const;

    Vector<MeshTree> meshes;
    Vector<TraceInstance> instances;
    // The instances the top level holds: those whose mesh has triangles.
    Vector<int> placed;
    Bvh topLevel;
    int topLevelFirstNode = -1;

    Vector<Vec4> nodes;
    Vector<Vec4> triangles;
    Vector<Vec4> instanceData;
};
} // namespace EACPModels::Blocks
