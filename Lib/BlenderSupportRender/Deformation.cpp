#include "Deformation.h"

#include <algorithm>
#include <cmath>

namespace BlenderSupport::Render
{
Span<const Mat4> ModelDeformation::skinPalette(int nodeIndex) const
{
    if (nodeIndex < 0 || nodeIndex >= skinPalettes.size())
        return {};

    return skinPalettes[nodeIndex];
}

Span<const float> ModelDeformation::morphWeightsOf(int nodeIndex) const
{
    if (nodeIndex < 0 || nodeIndex >= morphWeights.size())
        return {};

    return morphWeights[nodeIndex];
}

const Mat4* ModelDeformation::nodeWorldMatrix(int nodeIndex) const
{
    if (nodeIndex < 0 || nodeIndex >= nodeWorldMatrices.size())
        return nullptr;

    return &nodeWorldMatrices[nodeIndex];
}

Vector<ActiveMorphTarget> selectActiveMorphTargets(Span<const float> weights,
                                                   int targetCount)
{
    auto active = Vector<ActiveMorphTarget> {};
    auto count = std::min(weights.size(), targetCount);

    for (int i = 0; i < count; ++i)
    {
        if (weights[i] != 0.f && std::isfinite(weights[i]))
            active.add(ActiveMorphTarget {i, weights[i]});
    }

    std::stable_sort(active.begin(),
                     active.end(),
                     [](const ActiveMorphTarget& a, const ActiveMorphTarget& b)
                     { return std::abs(a.weight) > std::abs(b.weight); });

    if (active.size() > maxActiveMorphTargets)
        active.resize(maxActiveMorphTargets);

    return active;
}
} // namespace BlenderSupport::Render
