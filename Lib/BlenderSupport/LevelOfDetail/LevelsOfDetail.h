#pragma once

#include "../Model/Model.h"

namespace BlenderSupport
{
// Triangles in a mesh's triangle primitives.
int countTriangles(const Mesh& mesh);

// The chain whose finest level is this scene node, or null.
const LevelOfDetailChain* findLevelOfDetailChain(const Model& model, int nodeIndex);

// Sets each level's detailShare from its mesh's triangles over the finest
// level's.
void measureDetailShares(Model& model);

// The index in chain.levels of the coarsest level that keeps at least
// `detailShare` (0 to 1) of the finest level's triangles: 1 gives the finest,
// 0 the coarsest.
int chooseLevelForDetailShare(const LevelOfDetailChain& chain, float detailShare);

// The index in chain.levels of the first level whose screenCoverage the model's
// `screenCoverage` reaches, or -1 when it is below every level's, as
// MSFT_screencoverage culls a model too small to draw. A level without a
// screen coverage is always shown; a chain without any gives its finest.
int chooseLevelForScreenCoverage(const LevelOfDetailChain& chain,
                                 float screenCoverage);

// The share of a perspective viewport's area covered by the sphere around
// `worldBounds`, seen from `cameraPosition`: 1 when the camera is inside it.
float estimateScreenCoverage(const Bounds& worldBounds,
                             const Vec3& cameraPosition,
                             float verticalFieldOfView,
                             float aspectRatio);

// The mesh to draw for a scene node at `detailShare`: its chain's chosen
// level, or its own mesh when it has no chain.
int chooseMeshForDetailShare(const Model& model, int nodeIndex, float detailShare);

// Points every chained scene node at the mesh chosen for `detailShare`, so a
// renderer that knows nothing of levels of detail draws them. The chains are
// kept, so it can be called again with another share, 1 restoring the finest.
void showLevelsOfDetailForDetailShare(Model& model, float detailShare);
} // namespace BlenderSupport
