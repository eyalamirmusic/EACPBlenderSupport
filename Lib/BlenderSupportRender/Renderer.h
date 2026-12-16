#pragma once

#include "GpuModel.h"
#include "OrbitCamera.h"

#include <eacp/GPU/GPU.h>
#include <eacp/Graphics/Graphics.h>

namespace BlenderSupport::Render
{
namespace Graphics = eacp::Graphics;

struct BasicLitShader;

struct RenderOptions
{
    bool unlit = false;
    Vec3 lightDirection {0.4f, 0.8f, 0.5f};
    Graphics::Color clearColor {0.10f, 0.11f, 0.13f, 1.0f};
};

struct Renderer
{
    Renderer();
    ~Renderer();
    Renderer(Renderer&&) noexcept;
    Renderer& operator=(Renderer&&) noexcept;

    void draw(GPU::RenderPass& pass,
              const GpuModel& model,
              const OrbitCamera& camera,
              GPU::PixelFormat colorFormat,
              int sampleCount,
              const RenderOptions& options = {});

private:
    struct PipelineKey
    {
        GPU::PixelFormat colorFormat = GPU::PixelFormat::BGRA8Unorm;
        int sampleCount = 1;
        GPU::PrimitiveTopology topology = GPU::PrimitiveTopology::Triangles;
        GPU::CullMode cullMode = GPU::CullMode::Back;
        GPU::Winding frontFace = GPU::Winding::CounterClockwise;
        GPU::BlendMode blendMode = GPU::BlendMode::None;
        bool depthWrite = true;

        bool operator==(const PipelineKey&) const = default;
    };

    struct PipelineEntry
    {
        PipelineKey key;
        OwningPointer<BasicLitShader> shader;
    };

    BasicLitShader& shaderFor(const PipelineKey& key);

    Vector<PipelineEntry> pipelines;
};
} // namespace BlenderSupport::Render
