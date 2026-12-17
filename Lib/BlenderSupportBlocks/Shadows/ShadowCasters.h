#pragma once

#include "../Instances/InstanceStreams.h"
#include "ShadowMap.h"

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

// Draws prepared instances into a ShadowMap's caster pass, preparing its
// pipeline again whenever the map's target or bias changed.
template <MeshVertex Vertex>
class ShadowCasters final
{
public:
    void draw(GPU::RenderPass& pass,
              const ShadowMap& shadowMap,
              Span<const GpuMesh> meshes,
              const PreparedInstances& prepared)
    {
        if (preparedGeneration != shadowMap.getGeneration())
        {
            program.prepare(shadowMap.makeCasterPipeline());
            preparedGeneration = shadowMap.getGeneration();
        }

        program.lightViewProjection = shadowMap.getLightViewProjection();
        drawInstances(pass, program, meshes, prepared);
    }

    ShadowCasterProgram<Vertex>& getProgram() { return program; }

private:
    ShadowCasterProgram<Vertex> program;
    int preparedGeneration = -1;
};
} // namespace BlenderSupport::Blocks
