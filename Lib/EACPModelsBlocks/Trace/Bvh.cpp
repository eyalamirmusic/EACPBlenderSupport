#include "Bvh.h"

#include <algorithm>

namespace EACPModels::Blocks
{
namespace
{
float surfaceArea(const Bounds& bounds)
{
    if (bounds.empty())
        return 0.f;

    auto size = bounds.size();
    return 2.f * (size.x * size.y + size.y * size.z + size.z * size.x);
}

struct Bin
{
    Bounds bounds;
    int count = 0;
};

struct Split
{
    int axis = -1;
    int bin = 0;
    float cost = Bounds::limit;
};

class BinnedBuilder
{
public:
    BinnedBuilder(Span<const Bounds> primitivesToUse,
                  const BvhSettings& settingsToUse,
                  Bvh& bvhToFill)
        : primitives(primitivesToUse)
        , settings(settingsToUse)
        , bvh(bvhToFill)
    {
        for (const auto& box: primitives)
            centres.add(box.centre());
    }

    void build(int nodeIndex, int depth)
    {
        auto first = bvh.nodes[nodeIndex].first;
        auto count = bvh.nodes[nodeIndex].count;
        auto centreBounds = Bounds {};
        auto bounds = Bounds {};

        for (int i = first; i < first + count; ++i)
        {
            auto primitive = bvh.order[i];
            bounds.include(primitives[primitive]);
            centreBounds.include(centres[primitive]);
        }

        bvh.nodes[nodeIndex].bounds = bounds;

        if (count <= settings.maxLeafSize || depth >= settings.maxDepth)
            return;

        auto split = findSplit(first, count, centreBounds);
        auto middle = partition(first, count, centreBounds, split);

        if (middle == first || middle == first + count)
            middle = first + count / 2;

        auto left = bvh.nodes.size();
        bvh.nodes.add(BvhNode {{}, first, middle - first});
        bvh.nodes.add(BvhNode {{}, middle, first + count - middle});
        bvh.nodes[nodeIndex].first = left;
        bvh.nodes[nodeIndex].count = 0;

        build(left, depth + 1);
        build(left + 1, depth + 1);
    }

private:
    int binOf(int primitive, const Bounds& centreBounds, int axis) const
    {
        auto extent = centreBounds.maximum[axis] - centreBounds.minimum[axis];
        auto offset = centres[primitive][axis] - centreBounds.minimum[axis];
        auto bin =
            static_cast<int>(offset / extent * static_cast<float>(settings.bins));
        return std::clamp(bin, 0, settings.bins - 1);
    }

    Split findSplit(int first, int count, const Bounds& centreBounds) const
    {
        auto best = Split {};

        for (int axis = 0; axis < 3; ++axis)
        {
            if (centreBounds.maximum[axis] <= centreBounds.minimum[axis])
                continue;

            auto bins = Vector<Bin>(settings.bins);

            for (int i = first; i < first + count; ++i)
            {
                auto primitive = bvh.order[i];
                auto& bin = bins[binOf(primitive, centreBounds, axis)];
                bin.bounds.include(primitives[primitive]);
                ++bin.count;
            }

            auto rightArea = Vector<float>(settings.bins);
            auto rightCount = Vector<int>(settings.bins);
            auto right = Bounds {};
            auto rightTotal = 0;

            for (int bin = settings.bins - 1; bin > 0; --bin)
            {
                right.include(bins[bin].bounds);
                rightTotal += bins[bin].count;
                rightArea[bin] = surfaceArea(right);
                rightCount[bin] = rightTotal;
            }

            auto left = Bounds {};
            auto leftTotal = 0;

            for (int bin = 0; bin < settings.bins - 1; ++bin)
            {
                left.include(bins[bin].bounds);
                leftTotal += bins[bin].count;

                if (leftTotal == 0 || rightCount[bin + 1] == 0)
                    continue;

                auto cost =
                    surfaceArea(left) * static_cast<float>(leftTotal)
                    + rightArea[bin + 1] * static_cast<float>(rightCount[bin + 1]);

                if (cost < best.cost)
                    best = {axis, bin, cost};
            }
        }

        return best;
    }

    int partition(int first,
                  int count,
                  const Bounds& centreBounds,
                  const Split& split)
    {
        if (split.axis < 0)
            return first;

        auto begin = bvh.order.begin() + first;
        auto end = begin + count;
        auto middle = std::partition(
            begin,
            end,
            [&](int primitive)
            { return binOf(primitive, centreBounds, split.axis) <= split.bin; });
        return first + static_cast<int>(middle - begin);
    }

    Span<const Bounds> primitives;
    const BvhSettings& settings;
    Bvh& bvh;
    Vector<Vec3> centres;
};

int depthBelow(const Bvh& bvh, int node)
{
    if (bvh.nodes[node].isLeaf())
        return 1;

    auto left = bvh.nodes[node].first;
    return 1 + std::max(depthBelow(bvh, left), depthBelow(bvh, left + 1));
}
} // namespace

int Bvh::depth() const
{
    return empty() ? 0 : depthBelow(*this, 0);
}

Bvh buildBvh(Span<const Bounds> primitives, const BvhSettings& settings)
{
    auto bvh = Bvh {};

    if (primitives.empty())
        return bvh;

    for (int i = 0; i < static_cast<int>(primitives.size()); ++i)
        bvh.order.add(i);

    bvh.nodes.add(BvhNode {{}, 0, bvh.order.size()});
    BinnedBuilder(primitives, settings, bvh).build(0, 0);
    return bvh;
}

void refitBvh(Bvh& bvh, Span<const Bounds> primitives)
{
    for (int index = bvh.nodes.size() - 1; index >= 0; --index)
    {
        auto& node = bvh.nodes[index];
        auto bounds = Bounds {};

        if (node.isLeaf())
        {
            for (int i = node.first; i < node.first + node.count; ++i)
                bounds.include(primitives[bvh.order[i]]);
        }
        else
        {
            bounds.include(bvh.nodes[node.first].bounds);
            bounds.include(bvh.nodes[node.first + 1].bounds);
        }

        node.bounds = bounds;
    }
}

float bvhCost(const Bvh& bvh)
{
    if (bvh.empty())
        return 0.f;

    auto rootArea = surfaceArea(bvh.nodes[0].bounds);

    if (rootArea <= 0.f)
        return 0.f;

    auto cost = 0.f;

    for (const auto& node: bvh.nodes)
        cost += surfaceArea(node.bounds)
                * (node.isLeaf() ? static_cast<float>(node.count) : 1.f);

    return cost / rootArea;
}
} // namespace EACPModels::Blocks
