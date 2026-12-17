#pragma once

#include "SceneSurfaceProgram.h"

#include <BlenderSupportBlocks/BlenderSupportBlocks.h>

#include <eacp/Graphics/Graphics.h>

#include <optional>

// A small scene assembled from blender-support-blocks the way a game would:
// meshes in the compact 24-byte layout (a ground quad built here, a cube and a
// sphere extracted from models), one instance list with a per-instance colour
// and look, culled per pass, a shadow map, the stylised lighting, haze and the
// gradient sky, all in passes this view opens. The BlocksScene app shows it;
// BlocksRenderTests checks it.
namespace BlocksSceneDemo
{
namespace Blocks = BlenderSupport::Blocks;
namespace GPU = eacp::GPU;

using eacp::Vector;
using eacp::Maths::Mat4;
using eacp::Maths::Vec3;
using eacp::Maths::Vec4;

enum class SceneMesh
{
    Ground,
    Cube,
    Sphere
};

struct SceneSettings final
{
    Blocks::ShadowMapSettings shadows;
    Blocks::ToneCurve toneCurve = Blocks::ToneCurve::SoftShoulderGamma;
    bool cullInstances = true;
};

class BlocksSceneView : public GPU::GPUView
{
public:
    explicit BlocksSceneView(const SceneSettings& settingsToUse = {});

    void setSettings(const SceneSettings& settingsToUse);
    const SceneSettings& getSettings() const { return settings; }

    // Turns the camera slowly round the scene, for the app.
    void setOrbiting(bool shouldOrbit);

    void update(eacp::Threads::FrameTime time) override;
    void render(GPU::Frame& frame) override;

    // Sizes the view to width x height points and renders it at scale 1.
    eacp::Graphics::Image renderImage(int width, int height);

    Mat4 getViewProjection(float aspect) const;
    Vec3 getEye() const;

    // Where on the ground the pillar's shadow falls, halfway up it.
    Vec3 getPillarShadowPoint() const;
    // Ground nothing shades.
    static Vec3 getOpenGroundPoint() { return {2.5f, 0.f, 8.f}; }
    static Vec3 getFarGroundPoint() { return {0.f, 0.f, -70.f}; }

    const Blocks::StylisedLight& getLight() const { return light; }
    const Blocks::Haze& getHaze() const { return haze; }

    const Blocks::InstanceLists<SceneInstance>& getInstances() const
    {
        return instances;
    }

    const Vector<Blocks::BoundingSphere>& getMeshSpheres() const { return spheres; }

    const Blocks::PreparedInstances& getScenePass() const { return scenePass; }
    const Blocks::PreparedInstances& getShadowPass() const { return shadowPass; }

private:
    void addInstance(SceneMesh mesh, const Mat4& model, const SceneInstance& look);
    void placeInstances();
    void preparePipelines(GPU::Frame& frame);
    void drawShadows(GPU::Frame& frame);

    SceneSettings settings;
    Blocks::StylisedLight light;
    Blocks::Haze haze;
    Blocks::SkyGradient skyGradient;
    float orbitAngle = 0.f;
    bool orbiting = false;

    Vector<Blocks::GpuMesh> meshes;
    Vector<Blocks::BoundingSphere> spheres;
    Blocks::InstanceLists<SceneInstance> instances;
    Blocks::InstanceStreams<SceneInstance> streams;
    Blocks::PreparedInstances scenePass;
    Blocks::PreparedInstances shadowPass;

    Blocks::ShadowMap shadowMap;
    Blocks::ShadowCasters<Blocks::PositionNormalVertex> casters;
    SceneSurfaceProgram surface;
    Blocks::GradientSkyProgram sky;

    struct PipelineKey final
    {
        bool operator==(const PipelineKey&) const = default;

        GPU::PixelFormat colourFormat = GPU::PixelFormat::BGRA8Unorm;
        int sampleCount = 0;
        Blocks::ShadowFilter filter = Blocks::ShadowFilter::Off;
        Blocks::ToneCurve toneCurve = Blocks::ToneCurve::None;
    };

    std::optional<PipelineKey> preparedKey;
};
} // namespace BlocksSceneDemo
