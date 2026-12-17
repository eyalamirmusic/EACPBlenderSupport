#pragma once

#include "Deformation.h"
#include "Environment/EnvironmentLighting.h"
#include "Environment/SkyRenderer.h"
#include "GpuModel.h"
#include "OrbitCamera.h"
#include "PbrBinding.h"
#include "PbrEnvironment.h"
#include "Shadows/ShadowRenderer.h"
#include "Shadows/ShadowSettings.h"
#include "Tonemap.h"
#include "Transmission/SceneColour.h"

#include <BlenderSupport/Scene/SceneCamera.h>
#include <eacp/GPU/GPU.h>
#include <eacp/Graphics/Graphics.h>

#include <optional>

namespace BlenderSupport::Render
{
namespace Graphics = eacp::Graphics;

struct TonemapShader;

struct RenderOptions
{
    bool unlit = false;

    // Linear HDR radiance behind the model when the sky is hidden.
    Graphics::Color clearColor {0.040f, 0.042f, 0.046f, 1.0f};

    float exposure = 1.f;
    Tonemapper tonemapper = Tonemapper::KhronosPbrNeutral;
    int sampleCount = 4;

    // The sample count of the frame's own target, which the tonemap pass
    // draws into: the view's GPUView::sampleCount(). The scene is already
    // antialiased in the HDR target, so a view the renderer draws is best
    // made single-sampled (GPUView::setSampleCount(1)).
    int targetSampleCount = 1;

    // The environment as the background (true) or the clear colour (false).
    bool showSky = false;

    // Scales the environment's diffuse, specular and sky light; 0 turns the
    // image-based lighting off and leaves the punctual lights alone.
    float environmentIntensity = 1.f;

    // 0 shows the sky sharp; up to 1 blurs it through the prefiltered levels.
    float skyBlur = 0.f;

    // Shadow maps for the lights that cast them; off by default.
    ShadowSettings shadows;
};

// The scene pass's draw calls and the instances they drew: an instanced node
// costs one draw per primitive per handedness, except for blended primitives,
// which draw once per instance so they can be sorted. transmissiveDraws are
// the opaque and masked draws with KHR_materials_transmission, and
// sceneColourCopied says whether they saw the opaque scene through a copy of
// it (render() makes one when there are any) rather than the environment.
struct SceneDraws
{
    int draws = 0;
    int instances = 0;
    int transmissiveDraws = 0;
    bool sceneColourCopied = false;
};

// The display colour the clear colour ends up as after exposure, the
// tonemapper and the sRGB encode.
Graphics::Color displayedBackground(const RenderOptions& options);

// Forward PBR into an RGBA16Float target (MSAA when asked for and supported),
// then a tonemap pass into the drawable:
// opaque + masked front to back, the sky, blended back to front.
//
// With transmissive draws (KHR_materials_transmission) the scene pass is two,
// as in glTF-Sample-Viewer: the opaque and masked draws without transmission
// and the sky, then, after a SceneColourPyramid copy of that, the
// transmissive draws (which sample the copy) and the blended ones, on the
// same colour and depth.
struct Renderer
{
    static constexpr auto hdrFormat = GPU::TextureFormat::RGBA16Float;

    Renderer();
    ~Renderer();
    Renderer(Renderer&&) noexcept;
    Renderer& operator=(Renderer&&) noexcept;

    // The image-based lighting and sky. Until one is set, the renderer makes
    // EnvironmentLighting::neutral() on first use. render() bakes it.
    void setEnvironment(EnvironmentLighting environmentToUse);
    EnvironmentLighting& environment();
    bool hasEnvironment() const;

    // deformation is this frame's skin palettes, morph weights and node
    // matrices (see ModelDeformation); empty renders the rest pose.
    // With options.shadows on, the shadow maps are drawn first.
    void render(GPU::Frame& frame,
                const GpuModel& model,
                const SceneCamera& camera,
                const RenderOptions& options = {},
                const ModelDeformation& deformation = {});

    void render(GPU::Frame& frame,
                const GpuModel& model,
                const OrbitCamera& camera,
                const RenderOptions& options = {},
                const ModelDeformation& deformation = {});

    // Draws into a pass already open on a target with depth: the HDR target
    // render() makes, or a caller's own. Uses the environment only once it is
    // baked (render() bakes it), else a grey SH-only ambient, and the shadow
    // maps only when render() drew them this frame. Everything is drawn in
    // the one pass, so transmissive surfaces see the environment rather than
    // the scene behind them.
    void drawScene(GPU::RenderPass& pass,
                   const GpuModel& model,
                   const SceneCamera& camera,
                   GPU::PixelFormat colorFormat,
                   int sampleCount,
                   const RenderOptions& options = {},
                   const ModelDeformation& deformation = {});

    void drawScene(GPU::RenderPass& pass,
                   const GpuModel& model,
                   const OrbitCamera& camera,
                   GPU::PixelFormat colorFormat,
                   int sampleCount,
                   const RenderOptions& options = {},
                   const ModelDeformation& deformation = {});

    const GPU::Texture* hdrTarget() const;
    int hdrSampleCount() const;

    // What the last render() drew into the shadow maps.
    const ShadowFrame& shadowFrame() const;

    // What the last drawScene() submitted, or both of render()'s scene
    // passes.
    const SceneDraws& lastSceneDraws() const;

    // The copy of the opaque scene the last render() made for transmission.
    const SceneColourPyramid& sceneColour() const;

private:
    enum class ScenePart
    {
        everything,
        beforeCopy,
        afterCopy
    };

    struct PipelineKey
    {
        GPU::PixelFormat colorFormat = GPU::PixelFormat::RGBA16Float;
        int sampleCount = 1;
        GPU::PrimitiveTopology topology = GPU::PrimitiveTopology::Triangles;
        GPU::CullMode cullMode = GPU::CullMode::Back;
        GPU::Winding frontFace = GPU::Winding::CounterClockwise;
        GPU::BlendMode blendMode = GPU::BlendMode::None;
        bool depthWrite = true;
        PbrFeatures features;

        bool operator==(const PipelineKey&) const = default;
    };

    struct PipelineEntry
    {
        PipelineKey key;
        OwningPointer<PbrShader> shader;
    };

    struct HdrTargetKey
    {
        int width = 0;
        int height = 0;
        int sampleCount = 1;
        Vec4 clearColor;

        bool operator==(const HdrTargetKey&) const = default;
    };

    struct TonemapKey
    {
        GPU::PixelFormat colorFormat = GPU::PixelFormat::BGRA8Unorm;
        int sampleCount = 1;
        Tonemapper tonemapper = Tonemapper::KhronosPbrNeutral;

        bool operator==(const TonemapKey&) const = default;
    };

    PbrShader& shaderFor(const PipelineKey& key);
    TonemapShader& tonemapShaderFor(const TonemapKey& key);
    const GPU::Texture& hdrTargetFor(const HdrTargetKey& key);
    PbrEnvironment pbrEnvironment(const RenderOptions& options) const;
    GPU::BufferRange streamPalette(Span<const Mat4> palette);
    Vector<ShadowCaster> shadowCasters(const GpuModel& model,
                                       const ModelDeformation& deformation);

    void drawSky(GPU::RenderPass& pass,
                 const Mat4& view,
                 const Mat4& projection,
                 GPU::PixelFormat colorFormat,
                 int sampleCount,
                 const RenderOptions& options);

    void drawScenePart(GPU::RenderPass& pass,
                       const GpuModel& model,
                       const SceneCamera& camera,
                       GPU::PixelFormat colorFormat,
                       int sampleCount,
                       const RenderOptions& options,
                       const ModelDeformation& deformation,
                       ScenePart part,
                       const SceneColourPyramid* scene);

    Vector<PipelineEntry> pipelines;
    std::optional<GPU::Texture> hdrTexture;
    HdrTargetKey hdrKey;
    OwningPointer<TonemapShader> tonemapShader;
    TonemapKey tonemapKey;
    std::optional<EnvironmentLighting> environmentLighting;
    SkyRenderer sky;
    OwningPointer<GPU::StreamingBuffers> jointPalettes;
    ShadowRenderer shadowMaps;
    SceneColourPyramid sceneColourPyramid;
    SceneDraws sceneDraws;
};
} // namespace BlenderSupport::Render
