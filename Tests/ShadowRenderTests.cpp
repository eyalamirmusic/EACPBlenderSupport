#include "GoldenImages.h"
#include "InstanceExpansion.h"

#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/GPU/GPU.h>

#include <cmath>
#include <optional>
#include <string_view>

using namespace nano;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;
using eacp::GPU::Device;
using eacp::GPU::Frame;
using eacp::GPU::GPUView;
using eacp::Graphics::Color;
using eacp::Graphics::Image;

namespace ShadowRenderTests
{
namespace
{
constexpr auto shadowImageSize = 160;

// A 4 x 4 m ground at y = 0 and, unless asked not to, a 0.6 m cube floating
// with its centre at (0, 0.8, 0).
Model groundAndCube(bool withCube = true)
{
    auto model = Model {};
    auto material = Material {};
    material.baseColourFactor = {0.8f, 0.8f, 0.8f, 1.f};
    material.metallicFactor = 0.f;
    material.roughnessFactor = 0.9f;
    model.materials.add(material);

    auto addQuad = [](Primitive& primitive,
                      const Vec3& origin,
                      const Vec3& across,
                      const Vec3& up)
    {
        auto normal = normalize(cross(across, up));
        auto base = static_cast<std::uint32_t>(primitive.vertices.size());
        auto corners = Array<Vec3, 4> {
            origin, origin + across, origin + across + up, origin + up};
        auto uvs = Array<Vec2, 4> {
            Vec2 {0.f, 0.f}, Vec2 {1.f, 0.f}, Vec2 {1.f, 1.f}, Vec2 {0.f, 1.f}};

        for (int i = 0; i < 4; ++i)
        {
            auto vertex = Vertex {};
            vertex.position = corners[i];
            vertex.normal = normal;
            vertex.tangent = {
                normalize(across).x, normalize(across).y, normalize(across).z, 1.f};
            vertex.uv0 = uvs[i];
            primitive.vertices.add(vertex);
            primitive.bounds.include(corners[i]);
        }

        for (auto index: {0u, 1u, 2u, 0u, 2u, 3u})
            primitive.indices.add(base + index);
    };

    auto addMesh = [&](const Primitive& primitive)
    {
        auto mesh = Mesh {};
        mesh.bounds = primitive.bounds;
        mesh.primitives.add(primitive);
        model.meshes.add(mesh);
        model.bounds.include(mesh.bounds);

        auto node = Node {};
        node.meshIndex = model.meshes.size() - 1;
        model.nodes.add(node);
    };

    auto ground = Primitive {};
    ground.materialIndex = 0;
    addQuad(ground, {-2.f, 0.f, 2.f}, {4.f, 0.f, 0.f}, {0.f, 0.f, -4.f});
    addMesh(ground);

    if (withCube)
    {
        constexpr auto h = 0.3f;
        auto c = Vec3 {0.f, 0.8f, 0.f};
        auto cube = Primitive {};
        cube.materialIndex = 0;
        auto at = [&](float x, float y, float z) { return c + Vec3 {x, y, z} * h; };
        addQuad(cube, at(-1, -1, 1), {2 * h, 0, 0}, {0, 2 * h, 0});
        addQuad(cube, at(1, -1, -1), {-2 * h, 0, 0}, {0, 2 * h, 0});
        addQuad(cube, at(1, -1, 1), {0, 0, -2 * h}, {0, 2 * h, 0});
        addQuad(cube, at(-1, -1, -1), {0, 0, 2 * h}, {0, 2 * h, 0});
        addQuad(cube, at(-1, 1, 1), {2 * h, 0, 0}, {0, 0, -2 * h});
        addQuad(cube, at(-1, -1, -1), {2 * h, 0, 0}, {0, 0, 2 * h});
        addMesh(cube);
    }

    return model;
}

PunctualLight sunLight(const Vec3& direction)
{
    auto light = PunctualLight {};
    light.type = LightType::Directional;
    light.direction = normalize(direction);
    light.intensity = 3.f;
    return light;
}

PunctualLight pointLightAt(const Vec3& position)
{
    auto light = PunctualLight {};
    light.type = LightType::Point;
    light.position = position;
    light.intensity = 12.f;
    return light;
}

PunctualLight spotLightAt(const Vec3& position, const Vec3& target)
{
    auto light = PunctualLight {};
    light.type = LightType::Spot;
    light.position = position;
    light.direction = normalize(target - position);
    light.intensity = 20.f;
    light.innerConeAngle = 0.5f;
    light.outerConeAngle = 0.8f;
    return light;
}

SceneCamera overheadCamera()
{
    auto orbit = OrbitCamera {};
    orbit.target = {0.f, 0.3f, 0.f};
    orbit.yaw = 0.f;
    orbit.pitch = 1.1f;
    orbit.distance = 5.f;
    orbit.nearPlane = 0.05f;
    orbit.farPlane = 50.f;
    return orbit.sceneCamera();
}

RenderOptions shadowOptions(bool shadows)
{
    auto options = RenderOptions {};
    options.sampleCount = 1;
    options.tonemapper = Tonemapper::Clamp;
    options.environmentIntensity = 0.1f;
    options.shadows.enabled = shadows;
    options.shadows.directionalMapSize = 1024;
    options.shadows.spotMapSize = 512;
    options.shadows.pointMapSize = 256;
    return options;
}

struct ShadowSceneView final : GPUView
{
    ShadowSceneView(const Model& model,
                    const Vector<PunctualLight>& lights,
                    const SceneCamera& cameraToUse,
                    const RenderOptions& optionsToUse)
        : gpuModel(GpuModel::upload(model))
        , camera(cameraToUse)
        , options(optionsToUse)
    {
        setSampleCount(1);
        gpuModel.lights = lights;
        gpuModel.lightBuffer = makeLightBuffer(Device::shared(), lights);
        renderer.setEnvironment(EnvironmentLighting::neutral());
    }

    void render(Frame& frame) override
    {
        renderer.render(frame, gpuModel, camera, options);
    }

    GpuModel gpuModel;
    SceneCamera camera;
    RenderOptions options;
    Renderer renderer;
};

struct Rendered
{
    Image image;
    ShadowFrame shadows;
};

Rendered renderShadowScene(const Model& model,
                           const Vector<PunctualLight>& lights,
                           bool shadows,
                           const SceneCamera& camera = overheadCamera())
{
    auto view = ShadowSceneView {model, lights, camera, shadowOptions(shadows)};
    auto size = static_cast<float>(shadowImageSize);
    view.setBounds({0.f, 0.f, size, size});
    auto image = view.renderToImage(1.f);
    return {image, view.renderer.shadowFrame()};
}

float brightnessOf(const Color& colour)
{
    return (colour.r + colour.g + colour.b) / 3.f;
}

float brightnessAt(const Image& image, const SceneCamera& camera, const Vec3& point)
{
    auto clip = transformPoint(camera.viewProjection(1.f), point);
    auto size = static_cast<float>(image.width());
    auto x = static_cast<int>((clip.x * 0.5f + 0.5f) * size);
    auto y = static_cast<int>((0.5f - clip.y * 0.5f) * size);
    return brightnessOf(image.at(x, y));
}

// Where the cube's centre throws its shadow onto the ground.
Vec3 groundShadowOf(const Vec3& centre, const PunctualLight& light)
{
    auto travel = light.type == LightType::Directional ? light.direction
                                                       : centre - light.position;
    return centre + travel * (centre.y / -travel.y);
}

// The fraction of pixels the shadows darken by more than `threshold`, and
// the largest amount any pixel is brightened by.
struct ImageChange
{
    float darkenedFraction = 0.f;
    float largestBrightening = 0.f;
};

ImageChange changeBetween(const Image& without, const Image& with, float threshold)
{
    auto darkened = 0;
    auto brightening = 0.f;

    for (int y = 0; y < without.height(); ++y)
        for (int x = 0; x < without.width(); ++x)
        {
            auto delta =
                brightnessOf(with.at(x, y)) - brightnessOf(without.at(x, y));
            darkened += delta < -threshold ? 1 : 0;
            brightening = std::max(brightening, delta);
        }

    auto total = static_cast<float>(std::max(without.width() * without.height(), 1));
    return {static_cast<float>(darkened) / total, brightening};
}

void checkCubeShadow(const PunctualLight& light, std::string_view name)
{
    if (!Device::shared().isValid())
        return;

    auto lights = Vector<PunctualLight> {light};
    auto camera = overheadCamera();
    auto lit = renderShadowScene(groundAndCube(), lights, false);
    auto shadowed = renderShadowScene(groundAndCube(), lights, true);
    check(lit.image.isValid() && shadowed.image.isValid());
    check(shadowed.shadows.hasMaps());

    if (!lit.image.isValid() || !shadowed.image.isValid())
        return;

    GoldenImages::saveRender(shadowed.image, name);

    auto under = groundShadowOf({0.f, 0.8f, 0.f}, light);
    auto open = Vec3 {-1.3f, 0.f, 1.2f};

    auto shadowLit = brightnessAt(lit.image, camera, under);
    auto shadowDark = brightnessAt(shadowed.image, camera, under);
    auto openLit = brightnessAt(lit.image, camera, open);
    auto openShadowed = brightnessAt(shadowed.image, camera, open);

    check(
        shadowLit - shadowDark > 0.2f,
        eacp::Strings::format("the ground under the cube darkens: {:.3f} -> {:.3f}",
                              shadowLit,
                              shadowDark));
    check(std::abs(openShadowed - openLit) < 0.02f, "open ground keeps its light");

    auto change = changeBetween(lit.image, shadowed.image, 0.05f);
    check(change.darkenedFraction > 0.01f);
    check(change.largestBrightening < 0.02f, "shadows only take light away");
}

void checkNoAcne(const PunctualLight& light)
{
    if (!Device::shared().isValid())
        return;

    auto lights = Vector<PunctualLight> {light};
    auto lit = renderShadowScene(groundAndCube(false), lights, false);
    auto shadowed = renderShadowScene(groundAndCube(false), lights, true);
    check(shadowed.shadows.hasMaps());

    if (!lit.image.isValid() || !shadowed.image.isValid())
        return;

    auto change = changeBetween(lit.image, shadowed.image, 3.f / 255.f);
    check(change.darkenedFraction < 0.002f,
          eacp::Strings::format("{:.3f}% of a flat lit plane darkened",
                                change.darkenedFraction * 100.f));
}

std::optional<Model> loadLitRoom()
{
    auto result = importGltf(FilePath {BLENDER_OWN_ASSET_DIRECTORY} / "LitRoom.glb");
    check(result.model.has_value(), result.error);
    return result.model;
}
} // namespace
} // namespace ShadowRenderTests

using namespace ShadowRenderTests;

auto tSunShadow = test("Shadows/directionalLightShadowsTheGroundUnderTheCube") = []
{ checkCubeShadow(sunLight({1.f, -1.2f, 0.3f}), "CubeShadowSun"); };

auto tPointShadow = test("Shadows/pointLightShadowsTheGroundUnderTheCube") = []
{ checkCubeShadow(pointLightAt({-1.f, 2.5f, 0.f}), "CubeShadowPoint"); };

auto tSpotShadow = test("Shadows/spotLightShadowsTheGroundUnderTheCube") = []
{
    checkCubeShadow(spotLightAt({-1.f, 2.5f, 0.f}, {0.5f, 0.f, 0.f}),
                    "CubeShadowSpot");
};

auto tSunAcne = test("Shadows/flatPlaneUnderTheSunHasNoAcne") = []
{
    checkNoAcne(sunLight({0.7f, -0.7f, 0.2f}));
    checkNoAcne(sunLight({1.f, -0.35f, 0.2f}));
};

auto tLocalAcne = test("Shadows/flatPlaneUnderLocalLightsHasNoAcne") = []
{
    checkNoAcne(pointLightAt({-0.5f, 1.5f, 0.3f}));
    checkNoAcne(spotLightAt({-1.5f, 2.f, 1.f}, {0.f, 0.f, 0.f}));
};

auto tShadowsOff = test("Shadows/lightsThatCastNoShadowLeaveTheImageAsItWas") = []
{
    if (!Device::shared().isValid())
        return;

    auto light = sunLight({1.f, -1.2f, 0.3f});
    light.castsShadows = false;
    auto lights = Vector<PunctualLight> {light};

    auto off = renderShadowScene(groundAndCube(), lights, false);
    auto on = renderShadowScene(groundAndCube(), lights, true);
    check(!on.shadows.hasMaps());

    if (!off.image.isValid() || !on.image.isValid())
        return;

    auto same = GoldenImages::compareImages(on.image, off.image, 0);
    check(same.maxError == 0, same.describe());
};

auto tShadowFrame = test("Shadows/theFrameRecordsWhatItDrew") = []
{
    if (!Device::shared().isValid())
        return;

    auto lights =
        Vector<PunctualLight> {sunLight({1.f, -1.2f, 0.3f}),
                               pointLightAt({-1.f, 2.5f, 0.f}),
                               spotLightAt({-1.f, 2.5f, 0.f}, {0.5f, 0.f, 0.f})};
    auto rendered = renderShadowScene(groundAndCube(), lights, true);

    check(rendered.shadows.cascades.size() == maxShadowCascades);
    check(rendered.shadows.spotViewProjections.size() == 1);
    check(rendered.shadows.pointRange.has_value());
    check(rendered.shadows.mapPasses == maxShadowCascades + 1 + cubeFaceCount);
    check(rendered.shadows.casterDraws == rendered.shadows.mapPasses * 2);
};

auto tInstancedShadows = test("Shadows/everyInstanceOfAnInstancedMeshCasts") = []
{
    if (!Device::shared().isValid())
        return;

    constexpr auto spacing = 1.2f;
    auto offsets = Array<float, 3> {-spacing, 0.f, spacing};
    auto model = groundAndCube();
    for (auto x: offsets)
        model.nodes[1].instances.add(TRS {{x, 0.f, 0.f}, {}, {1.f, 1.f, 1.f}});

    auto light = sunLight({1.f, -1.2f, 0.3f});
    auto lights = Vector<PunctualLight> {light};
    auto camera = overheadCamera();
    auto lit = renderShadowScene(model, lights, false);
    auto shadowed = renderShadowScene(model, lights, true);
    check(shadowed.shadows.casterDraws == shadowed.shadows.mapPasses * 2,
          "the ground and one instanced draw per shadow map pass");

    if (!lit.image.isValid() || !shadowed.image.isValid())
        return;

    for (auto x: offsets)
    {
        auto under = groundShadowOf({x, 0.8f, 0.f}, light);
        auto before = brightnessAt(lit.image, camera, under);
        auto after = brightnessAt(shadowed.image, camera, under);
        check(before - after > 0.2f,
              eacp::Strings::format(
                  "instance at x = {:.1f} shadows the ground: {:.3f} -> {:.3f}",
                  x,
                  before,
                  after));
    }
};

// Every map kind (cascades, a spot layer, the point cube's faces) drawn from
// instanced casters, one of them mirrored, against the same scene with each
// instance a node of its own.
auto tInstancedShadowsMatch =
    test("Shadows/instancedCastersMatchPerInstanceCasters") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = groundAndCube();
    auto& instances = model.nodes[1].instances;
    instances.add(TRS {{-1.2f, 0.f, 0.f}, {}, {1.f, 1.f, 1.f}});
    instances.add(TRS {{0.f, 0.2f, 0.f},
                       Quat::fromAxisAngle({0.f, 1.f, 0.f}, 0.7f),
                       {-1.f, 1.f, 1.f}});
    instances.add(TRS {{1.2f, 0.f, 0.3f}, {}, {0.7f, 1.4f, 0.7f}});

    auto lights =
        Vector<PunctualLight> {sunLight({1.f, -1.2f, 0.3f}),
                               pointLightAt({-1.f, 2.5f, -0.6f}),
                               spotLightAt({0.8f, 2.2f, 1.2f}, {0.f, 0.f, 0.f})};

    auto instanced = renderShadowScene(model, lights, true);
    auto expanded = renderShadowScene(expandInstances(model), lights, true);
    const auto& passes = instanced.shadows.mapPasses;
    check(instanced.shadows.casterDraws == passes * 3, "ground + two batches");
    check(expanded.shadows.casterDraws == expanded.shadows.mapPasses * 4);

    if (!instanced.image.isValid() || !expanded.image.isValid())
        return;

    auto comparison = GoldenImages::compareImages(
        instanced.image, expanded.image, GoldenImages::Tolerance {}.pixelThreshold);
    check(comparison.passes(GoldenImages::Tolerance {}), comparison.describe());
};

auto tGoldenShadowedCube = test("Golden/shadowedCube") = []
{
    if (!Device::shared().isValid())
        return;

    auto lights =
        Vector<PunctualLight> {sunLight({1.f, -1.2f, 0.3f}),
                               pointLightAt({-1.f, 2.5f, -0.6f}),
                               spotLightAt({0.8f, 2.2f, 1.2f}, {0.f, 0.f, 0.f})};
    lights[0].intensity = 1.2f;
    lights[1].intensity = 3.f;
    lights[2].intensity = 6.f;

    auto rendered = renderShadowScene(groundAndCube(), lights, true);
    check(rendered.image.isValid());
    check(rendered.image.isValid()
          && GoldenImages::matchesGolden(rendered.image, "ShadowedCube"));
};

auto tGoldenLitRoom = test("Golden/litRoomFromItsCamera") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = loadLitRoom();
    if (!model)
        return;

    auto nodes = cameraNodes(*model);
    check(nodes.size() == 1);
    if (nodes.empty())
        return;

    auto camera = cameraFromNode(model->cameras[model->nodes[nodes[0]].cameraIndex],
                                 worldMatrices(*model)[nodes[0]]);

    auto view = ShadowSceneView {
        *model, sceneLightsOrDefaultRig(*model), camera, shadowOptions(true)};
    view.options.environmentIntensity = 0.15f;
    view.options.exposure = 0.6f;
    view.options.tonemapper = Tonemapper::KhronosPbrNeutral;
    view.setBounds({0.f, 0.f, 256.f, 192.f});

    auto image = view.renderToImage(1.f);
    check(image.isValid());
    check(view.renderer.shadowFrame().hasMaps());
    check(image.isValid() && GoldenImages::matchesGolden(image, "LitRoom"));
};
