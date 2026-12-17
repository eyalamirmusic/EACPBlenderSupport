#include "LevelsOfDetail.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace BlenderSupport
{
namespace
{
bool hasMesh(const Model& model, int meshIndex)
{
    return meshIndex >= 0 && meshIndex < model.meshes.size();
}

bool hasAnyScreenCoverage(const LevelOfDetailChain& chain)
{
    return std::any_of(chain.levels.begin(),
                       chain.levels.end(),
                       [](const DetailLevel& level)
                       { return level.screenCoverage != noScreenCoverage; });
}

float getScreenCoverageThreshold(const DetailLevel& level)
{
    return level.screenCoverage == noScreenCoverage ? 0.f : level.screenCoverage;
}
} // namespace

int countTriangles(const Mesh& mesh)
{
    auto triangles = 0;

    for (const auto& primitive: mesh.primitives)
    {
        if (primitive.topology != Topology::Triangles)
            continue;

        auto corners = primitive.indices.empty() ? primitive.vertices.size()
                                                 : primitive.indices.size();
        triangles += static_cast<int>(corners / 3);
    }

    return triangles;
}

const LevelOfDetailChain* findLevelOfDetailChain(const Model& model, int nodeIndex)
{
    for (const auto& chain: model.levelOfDetailChains)
    {
        if (chain.nodeIndex == nodeIndex && !chain.levels.empty())
            return &chain;
    }

    return nullptr;
}

void measureDetailShares(Model& model)
{
    for (auto& chain: model.levelOfDetailChains)
    {
        if (chain.levels.empty() || !hasMesh(model, chain.levels[0].meshIndex))
            continue;

        auto finestTriangles =
            countTriangles(model.meshes[chain.levels[0].meshIndex]);

        for (auto& level: chain.levels)
        {
            if (!hasMesh(model, level.meshIndex) || finestTriangles == 0)
            {
                level.detailShare = 1.f;
                continue;
            }

            auto triangles = countTriangles(model.meshes[level.meshIndex]);
            level.detailShare =
                static_cast<float>(triangles) / static_cast<float>(finestTriangles);
        }
    }
}

int chooseLevelForDetailShare(const LevelOfDetailChain& chain, float detailShare)
{
    constexpr auto tolerance = 1e-4f;
    auto wanted = std::clamp(detailShare, 0.f, 1.f) - tolerance;
    auto chosen = 0;

    for (int i = 0; i < chain.levels.size(); ++i)
    {
        auto share = chain.levels[i].detailShare;

        if (share >= wanted && share < chain.levels[chosen].detailShare)
            chosen = i;
    }

    return chosen;
}

int chooseLevelForScreenCoverage(const LevelOfDetailChain& chain,
                                 float screenCoverage)
{
    if (!hasAnyScreenCoverage(chain))
        return 0;

    for (int i = 0; i < chain.levels.size(); ++i)
    {
        if (screenCoverage >= getScreenCoverageThreshold(chain.levels[i]))
            return i;
    }

    return -1;
}

float estimateScreenCoverage(const Bounds& worldBounds,
                             const Vec3& cameraPosition,
                             float verticalFieldOfView,
                             float aspectRatio)
{
    if (worldBounds.empty() || aspectRatio <= 0.f || verticalFieldOfView <= 0.f)
        return 0.f;

    auto radius = length(worldBounds.size()) * 0.5f;
    auto distance = length(cameraPosition - worldBounds.centre());

    if (distance <= radius)
        return 1.f;

    auto tangentOfSphereAngle =
        radius / std::sqrt(distance * distance - radius * radius);
    auto projectedRadius =
        tangentOfSphereAngle / std::tan(verticalFieldOfView * 0.5f);
    auto viewportArea = 4.f * aspectRatio;
    auto discArea = std::numbers::pi_v<float> * projectedRadius * projectedRadius;

    return std::min(1.f, discArea / viewportArea);
}

int chooseMeshForDetailShare(const Model& model, int nodeIndex, float detailShare)
{
    if (const auto* chain = findLevelOfDetailChain(model, nodeIndex))
        return chain->levels[chooseLevelForDetailShare(*chain, detailShare)]
            .meshIndex;

    if (nodeIndex < 0 || nodeIndex >= model.nodes.size())
        return -1;

    return model.nodes[nodeIndex].meshIndex;
}

void showLevelsOfDetailForDetailShare(Model& model, float detailShare)
{
    for (const auto& chain: model.levelOfDetailChains)
    {
        if (chain.levels.empty() || chain.nodeIndex < 0
            || chain.nodeIndex >= model.nodes.size())
            continue;

        auto level = chooseLevelForDetailShare(chain, detailShare);
        model.nodes[chain.nodeIndex].meshIndex = chain.levels[level].meshIndex;
    }
}
} // namespace BlenderSupport
