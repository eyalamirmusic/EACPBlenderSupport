#include "GoldenScenes.h"

#include <eacp/Core/Utils/Environment.h>
#include <eacp/Core/Utils/Format.h>

#include <cstdint>
#include <functional>

namespace GoldenScenes
{
using eacp::GPU::Device;
using eacp::GPU::Frame;
using eacp::Graphics::Image;

namespace
{
RenderOptions unmultisampled()
{
    auto options = RenderOptions {};
    options.sampleCount = 1;
    return options;
}

SceneResult loadModel(const FilePath& path)
{
    auto result = importGltf(path);

    if (!result.model)
        return {.scene = std::nullopt,
                .error = eacp::Strings::format("{}: {}", path.str(), result.error)};

    auto scene = Scene {};
    scene.model = std::move(*result.model);
    scene.options = unmultisampled();
    return {.scene = std::move(scene), .error = {}};
}

SceneResult ownAsset(std::string_view fileName)
{
    return loadModel(FilePath {BLENDER_OWN_ASSET_DIRECTORY} / fileName);
}

SceneResult materialGrid(bool showSky, float environmentIntensity)
{
    auto scene = Scene {};
    scene.model = makeMaterialGrid();
    scene.options = unmultisampled();
    scene.options.showSky = showSky;
    scene.options.environmentIntensity = environmentIntensity;
    scene.width = 256;
    scene.height = 192;
    return {.scene = std::move(scene), .error = {}};
}

SceneResult turnedOwnAsset(std::string_view fileName)
{
    auto result = ownAsset(fileName);

    if (result.scene)
        result.scene->camera =
            FramedOrbit {.yaw = 0.45f, .pitch = 0.30f, .zoom = 1.f};

    return result;
}

SceneResult shadowedCube()
{
    auto lights =
        Vector<PunctualLight> {sunLight({1.f, -1.2f, 0.3f}),
                               pointLightAt({-1.f, 2.5f, -0.6f}),
                               spotLightAt({0.8f, 2.2f, 1.2f}, {0.f, 0.f, 0.f})};
    lights[0].intensity = 1.2f;
    lights[1].intensity = 3.f;
    lights[2].intensity = 6.f;

    auto scene = Scene {};
    scene.model = groundAndCube();
    scene.camera = overheadCamera();
    scene.lights = lights;
    scene.options = shadowOptions(true);
    scene.width = shadowImageSize;
    scene.height = shadowImageSize;
    return {.scene = std::move(scene), .error = {}};
}

// The room from the camera it was authored with, as the LitScene demo opens it.
SceneResult litRoom()
{
    auto result = ownAsset("LitRoom.glb");

    if (!result.scene)
        return result;

    auto& scene = *result.scene;
    auto nodes = cameraNodes(scene.model);

    if (nodes.size() != 1)
        return {.scene = std::nullopt, .error = "LitRoom.glb: not one camera"};

    auto& node = scene.model.nodes[nodes[0]];
    scene.camera = cameraFromNode(scene.model.cameras[node.cameraIndex],
                                  worldMatrices(scene.model)[nodes[0]]);
    scene.lights = sceneLightsOrDefaultRig(scene.model);
    scene.options = shadowOptions(true);
    scene.options.environmentIntensity = 0.15f;
    scene.options.exposure = 0.6f;
    scene.options.tonemapper = Tonemapper::KhronosPbrNeutral;
    scene.width = 256;
    scene.height = 192;
    return result;
}

#ifdef BLENDER_SAMPLE_DIRECTORY
// A Khronos KHR_materials_* model from the front, as glTF-Sample-Viewer's
// screenshots show it.
SceneResult
    sample(std::string_view fileName, float zoom, int width = 320, int height = 240)
{
    auto result = loadModel(FilePath {BLENDER_SAMPLE_DIRECTORY} / fileName);

    if (result.scene)
    {
        result.scene->camera = FramedOrbit {.yaw = 0.f, .pitch = 0.f, .zoom = zoom};
        result.scene->width = width;
        result.scene->height = height;
    }

    return result;
}
#endif

struct Entry
{
    std::string name;
    std::function<SceneResult()> make;
};

Vector<Entry> entries()
{
    auto list = Vector<Entry> {
        {"MaterialGridStudio", [] { return materialGrid(true, 1.f); }},
        {"MaterialGridDirectOnly", [] { return materialGrid(false, 0.f); }},
        {"CheckerCube", [] { return turnedOwnAsset("CheckerCube.glb"); }},
        {"MultiMaterial", [] { return turnedOwnAsset("MultiMaterial.glb"); }},
        {"ShadowedCube", shadowedCube},
        {"LitRoom", litRoom},
    };

#ifdef BLENDER_SAMPLE_DIRECTORY
    // Portrait for the clearcoat, so all six rows and the column labels fit.
    list.add({"EmissiveStrengthTest",
              [] { return sample("EmissiveStrengthTest.glb", 0.6f); }});
    list.add({"UnlitTest", [] { return sample("UnlitTest.glb", 0.9f); }});
    list.add({"ClearCoatTest",
              [] { return sample("ClearCoatTest.glb", 0.66f, 256, 320); }});
    list.add({"SpecularTest", [] { return sample("SpecularTest.glb", 0.6f); }});
    list.add(
        {"TransmissionTest", [] { return sample("TransmissionTest.glb", 0.6f); }});
    list.add({"IORTestGrid", [] { return sample("IORTestGrid.glb", 0.6f); }});
    list.add(
        {"AttenuationTest", [] { return sample("AttenuationTest.glb", 0.6f); }});
#endif

    return list;
}

SceneCamera cameraFor(const Scene& scene, const Bounds& bounds)
{
    if (auto* fixed = std::get_if<SceneCamera>(&scene.camera))
        return *fixed;

    auto& framed = std::get<FramedOrbit>(scene.camera);
    auto orbit = OrbitCamera {};
    orbit.frame(bounds);
    orbit.yaw = framed.yaw;
    orbit.pitch = framed.pitch;
    orbit.distance *= framed.zoom;
    return orbit.sceneCamera();
}
} // namespace

Vector<std::string> names()
{
    auto result = Vector<std::string> {};

    for (auto& entry: entries())
        result.add(entry.name);

    return result;
}

SceneResult makeScene(std::string_view name)
{
    for (auto& entry: entries())
        if (entry.name == name)
            return entry.make();

    return {.scene = std::nullopt,
            .error = eacp::Strings::format("no golden scene named {}", name)};
}

SceneView::SceneView(const Scene& scene)
    : gpuModel(GpuModel::upload(scene.model))
    , camera(cameraFor(scene, gpuModel.bounds))
    , options(scene.options)
{
    setSampleCount(1);

    if (scene.lights)
    {
        gpuModel.lights = *scene.lights;
        gpuModel.lightBuffer = makeLightBuffer(Device::shared(), *scene.lights);
    }

    auto environment = EnvironmentSettings {};
    environment.useGpuMipGeneration =
        !eacp::getEnvFlag("BLENDER_SUPPORT_DRAWN_ENVIRONMENT_MIPS");
    renderer.setEnvironment(EnvironmentLighting::neutral(environment));
}

void SceneView::render(Frame& frame)
{
    renderer.render(frame, gpuModel, camera, options);
}

Image renderScene(const Scene& scene)
{
    auto view = SceneView {scene};
    view.setBounds({0.f,
                    0.f,
                    static_cast<float>(scene.width),
                    static_cast<float>(scene.height)});
    return view.renderToImage(1.f);
}

Model groundAndCube(bool withCube)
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
} // namespace GoldenScenes
