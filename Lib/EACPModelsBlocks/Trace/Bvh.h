#pragma once

#include "../Common.h"

#include <EACPModels/Maths/Bounds.h>

// A bounding volume hierarchy over any primitives given as boxes, built with a
// binned surface-area heuristic. Children follow their parent in the node
// list and sit side by side (left, left + 1), so a walk from the back of the
// list to the front refits every node after the nodes under it.
namespace EACPModels::Blocks
{
struct BvhNode
{
    Bounds bounds;
    // An inner node's left child, or a leaf's first entry in Bvh::order.
    int first = 0;
    // How many primitives a leaf holds; 0 for an inner node.
    int count = 0;

    bool isLeaf() const { return count > 0; }
};

struct BvhSettings
{
    int maxLeafSize = 4;
    // Deeper than this, a node becomes a leaf whatever it holds, so a walk's
    // stack (traceStackSize entries) never overflows.
    int maxDepth = 30;
    int bins = 12;
};

struct Bvh
{
    Vector<BvhNode> nodes;
    // The primitives in leaf order: a leaf holds order[first .. first + count).
    Vector<int> order;

    bool empty() const { return nodes.empty(); }
    int depth() const;
};

Bvh buildBvh(Span<const Bounds> primitives, const BvhSettings& settings = {});

// The same tree around primitives that moved: every leaf's box from the
// primitives it holds, every inner box from its children's.
void refitBvh(Bvh& bvh, Span<const Bounds> primitives);

// The surface-area cost of a tree, relative to its root's area: what a
// better build lowers.
float bvhCost(const Bvh& bvh);
} // namespace EACPModels::Blocks
