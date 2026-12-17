#pragma once

#include <BlenderSupport/Animation/Skeleton.h>
#include <BlenderSupport/Scene/SceneCamera.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
namespace GPU = eacp::GPU;

struct OverlayShader;
struct OverlayVertex;

struct SkeletonOverlayOptions
{
    GPU::PixelFormat colorFormat = GPU::PixelFormat::BGRA8Unorm;
    int sampleCount = 1;

    // In pixels of the target.
    float boneWidth = 2.f;
    float jointSize = 6.f;

    // Display colours, drawn as they are into the target.
    Vec4 boneColour {1.f, 0.78f, 0.15f, 1.f};
    Vec4 jointColour {0.15f, 0.85f, 1.f, 1.f};
    float opacity = 0.9f;
};

// Draws a skeleton over a finished picture: each bone as a screen-space bar
// of constant pixel width and each joint as a square, with no depth test so
// the bones show through the mesh. Built from triangles so the width is the
// same on every backend, where line rasterisation is always one pixel.
class SkeletonOverlay
{
public:
    SkeletonOverlay();
    ~SkeletonOverlay();
    SkeletonOverlay(SkeletonOverlay&&) noexcept;
    SkeletonOverlay& operator=(SkeletonOverlay&&) noexcept;

    void draw(GPU::RenderPass& pass,
              Span<const BoneSegment> bones,
              Span<const Vec3> joints,
              const Mat4& viewProjection,
              const SkeletonOverlayOptions& options = {});

    // Draws every skin of the model, posed by nodeWorlds (a PoseDeformation's
    // nodeWorlds()), over what the frame already holds: a pass of its own
    // that keeps the picture, in the drawable's format. targetSampleCount is
    // the view's GPUView::sampleCount(). Does nothing for a model without
    // skins.
    void drawOver(GPU::Frame& frame,
                  const Model& model,
                  Span<const Mat4> nodeWorlds,
                  const SceneCamera& camera,
                  int targetSampleCount,
                  const SkeletonOverlayOptions& options = {});

private:
    struct PipelineKey
    {
        GPU::PixelFormat colorFormat = GPU::PixelFormat::BGRA8Unorm;
        int sampleCount = 1;

        bool operator==(const PipelineKey&) const = default;
    };

    struct PipelineEntry
    {
        PipelineKey key;
        OwningPointer<OverlayShader> shader;
    };

    OverlayShader& shaderFor(const PipelineKey& key);

    Vector<PipelineEntry> pipelines;
    OwningPointer<GPU::StreamingBuffers> vertexArena;
};
} // namespace BlenderSupport::Render
