#pragma once

#include "../Instances/InstanceStreams.h"
#include "CascadedShadowMap.h"
#include "PointShadowMap.h"
#include "ShadowMap.h"
#include "SpotShadowMaps.h"

namespace BlenderSupport::Blocks
{
// Depth only, from the light: reads a mesh's positions and the instance
// transforms, nothing of the game's own per-instance data, so one program
// per vertex layout serves every game. Compiled at build time for this
// library's layouts (Shaders/BlocksShaderSet.cpp).
template <MeshVertex Vertex>
struct ShadowCasterProgram final : ComposedProgram
{
    GPU::Uniform<GPU::Float4x4> lightViewProjection;

    EACP_SHADER(lightViewProjection)

    ShadowCasterProgram() { compile(); }

    void define() override
    {
        using eacp::GPU::float4;

        auto position = vertexInput(&Vertex::position);
        auto instance = pullInstanceTransform(*this, false);

        setPosition(lightViewProjection * float4(instance.point(position), 1.f));
        setFragment(float4(constant(0.f), 0.f, 0.f, 1.f));
    }
};

// Draws prepared instances into a ShadowMap's caster pass, or a cascade's of a
// CascadedShadowMap, a spot light's of SpotShadowMaps or a face's of a
// PointShadowMap, preparing its pipeline again whenever the map it draws
// into, or that map's target or bias, changed. A map's layers and faces share
// one pipeline, so each of them draws through one ShadowCasters.
template <MeshVertex Vertex>
class ShadowCasters final
{
public:
    void draw(GPU::RenderPass& pass,
              const ShadowMap& shadowMap,
              Span<const GpuMesh> meshes,
              const PreparedInstances& prepared)
    {
        preparePipelineFor(shadowMap);
        program.lightViewProjection = shadowMap.getLightViewProjection();
        drawInstances(pass, program, meshes, prepared);
    }

    void draw(GPU::RenderPass& pass,
              const CascadedShadowMap& shadowMap,
              int cascade,
              Span<const GpuMesh> meshes,
              const PreparedInstances& prepared)
    {
        preparePipelineFor(shadowMap);
        program.lightViewProjection = shadowMap.getCascade(cascade).viewProjection;
        drawInstances(pass, program, meshes, prepared);
    }

    void draw(GPU::RenderPass& pass,
              const SpotShadowMaps& shadowMaps,
              int spot,
              Span<const GpuMesh> meshes,
              const PreparedInstances& prepared)
    {
        preparePipelineFor(shadowMaps);
        program.lightViewProjection = shadowMaps.getSpot(spot).viewProjection;
        drawInstances(pass, program, meshes, prepared);
    }

    void draw(GPU::RenderPass& pass,
              const PointShadowMap& shadowMap,
              int face,
              Span<const GpuMesh> meshes,
              const PreparedInstances& prepared)
    {
        preparePipelineFor(shadowMap);
        program.lightViewProjection = shadowMap.getFaceViewProjection(face);
        drawInstances(pass, program, meshes, prepared);
    }

    ShadowCasterProgram<Vertex>& getProgram() { return program; }
    const ShadowCasterProgram<Vertex>& getProgram() const { return program; }

private:
    template <typename Map>
    void preparePipelineFor(const Map& shadowMap)
    {
        if (preparedFor == &shadowMap
            && preparedGeneration == shadowMap.getGeneration())
            return;

        program.prepare(shadowMap.makeCasterPipeline());
        preparedFor = &shadowMap;
        preparedGeneration = shadowMap.getGeneration();
    }

    ShadowCasterProgram<Vertex> program;
    const void* preparedFor = nullptr;
    int preparedGeneration = -1;
};
} // namespace BlenderSupport::Blocks
