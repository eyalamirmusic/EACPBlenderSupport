#pragma once

#include "../Common.h"

namespace BlenderSupport
{
inline constexpr float noScreenCoverage = -1.f;

struct DetailLevel
{
    int nodeIndex = -1;
    int meshIndex = -1;

    // The level's triangles as a share of the finest level's: 1 for the
    // finest, 0.5 for a level with half its triangles.
    float detailShare = 1.f;

    // MSFT_screencoverage: the smallest share of the viewport the model may
    // cover and still show this level, or noScreenCoverage.
    float screenCoverage = noScreenCoverage;
};

// MSFT_lod: a scene node's mesh and the coarser meshes that may stand in for
// it, finest first. levels[0] is the scene node itself; the others are nodes
// outside the scene, whose meshes are drawn at the scene node's transform.
struct LevelOfDetailChain
{
    int nodeIndex = -1;
    Vector<DetailLevel> levels;
};
} // namespace BlenderSupport
