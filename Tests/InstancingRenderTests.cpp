#include "GoldenImages.h"
#include "InstanceExpansion.h"

#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/GPU/GPU.h>
#include <eacp/TestSupport/Pixels.h>

#include <cmath>
#include <optional>

using namespace nano;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;
using eacp::GPU::Device;
using eacp::GPU::Frame;
using eacp::GPU::GPUView;
using eacp::Graphics::Color;
using eacp::Graphics::Image;
using eacp::Testing::countPixels;
using eacp::Testing::isNearColor;

namespace
{
constexpr auto imageSize = 128;
constexpr auto instanceSpacing = 1.6f;

struct InstancedView final : GPUView
{
    InstancedView(const Model& model, const OrbitCamera& cameraToUse)
        : gpuModel(GpuModel::upload(model))
        , camera(cameraToUse)
    {
        options.sampleCount = 1;
        options.unlit = true;
        options.tonemapper = Tonemapper::Clamp;
        options.clearColor = {0.f, 0.f, 0.f, 1.f};
        setSampleCount(1);
    }

    void render(Frame& frame) override
    {
        auto deformation = ModelDeformation {};
        deformation.nodeWorldMatrices = nodeWorldMatrices;
        renderer.render(frame, gpuModel, camera, options, deformation);
    }

    Image renderAt(int size)
    {
        setBounds({0.f, 0.f, static_cast<float>(size), static_cast<float>(size)});
        return renderToImage(1.f);
    }

    GpuModel gpuModel;
    OrbitCamera camera;
    RenderOptions options;
    Renderer renderer;
    Vector<Mat4> nodeWorldMatrices;
};

// A unit quad facing +z, drawn by one node at three instances along x, each
// scaled along x by its entry of xScales (a negative one mirrors it).
Model instancedQuads(const Array<float, 3>& xScales = {1.f, 1.f, 1.f})
{
    auto primitive = Primitive {};
    primitive.materialIndex = 0;
    for (auto corner: {Vec3 {-.5f, -.5f, 0.f},
                       Vec3 {.5f, -.5f, 0.f},
                       Vec3 {.5f, .5f, 0.f},
                       Vec3 {-.5f, .5f, 0.f}})
    {
        auto vertex = Vertex {};
        vertex.position = corner;
        vertex.normal = {0.f, 0.f, 1.f};
        primitive.vertices.add(vertex);
        primitive.bounds.include(corner);
    }
    primitive.indices.add({0u, 1u, 2u, 0u, 2u, 3u});

    auto model = Model {};
    auto& mesh = model.meshes.emplace_back();
    mesh.bounds = primitive.bounds;
    mesh.primitives.add(std::move(primitive));
    model.materials.add(Material {});

    auto& node = model.nodes.emplace_back();
    node.meshIndex = 0;
    auto offsets = Array<float, 3> {-instanceSpacing, 0.f, instanceSpacing};
    for (int i = 0; i < 3; ++i)
        node.instances.add(TRS {{offsets[i], 0.f, 0.f}, {}, {xScales[i], 1.f, 1.f}});

    model.scenes.emplace_back().roots.add(0);
    model.defaultScene = 0;
    return model;
}

OrbitCamera frontCamera()
{
    auto camera = OrbitCamera {};
    camera.yaw = 0.f;
    camera.pitch = 0.f;
    camera.distance = 6.f;
    return camera;
}

// The image pixel a world point lands on, rows counted from the top.
Color pixelAt(const Image& image, const OrbitCamera& camera, const Vec3& point)
{
    auto clip =
        camera.viewProjectionMatrix(1.f) * Vec4 {point.x, point.y, point.z, 1.f};
    auto x = (clip.x / clip.w * 0.5f + 0.5f) * static_cast<float>(image.width());
    auto y = (0.5f - clip.y / clip.w * 0.5f) * static_cast<float>(image.height());
    return image.at(static_cast<int>(x), static_cast<int>(y));
}

bool isLit(const Color& pixel)
{
    return isNearColor(pixel, {1.f, 1.f, 1.f, 1.f}, 0.05f);
}

bool isBlack(const Color& pixel)
{
    return isNearColor(pixel, {0.f, 0.f, 0.f, 1.f}, 0.05f);
}

int checkInstancesAt(const Image& image, const OrbitCamera& camera, float y)
{
    auto lit = 0;
    for (auto x: {-instanceSpacing, 0.f, instanceSpacing})
    {
        auto pixel = pixelAt(image, camera, {x, y, 0.f});
        check(isLit(pixel), "instance drawn");
        lit += isLit(pixel) ? 1 : 0;
    }
    for (auto x: {-instanceSpacing / 2, instanceSpacing / 2})
        check(isBlack(pixelAt(image, camera, {x, y, 0.f})), "gap between instances");
    return lit;
}
} // namespace

auto tInstancesDrawn = test("Instancing/everyInstanceDrawn") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = instancedQuads();
    auto view = InstancedView {model, frontCamera()};
    check(view.gpuModel.instances.size() == 1);
    check(view.gpuModel.instances[0].instanceBatches.size() == 1);
    check(view.gpuModel.instances[0].instanceCount() == 3);
    check(std::abs(view.gpuModel.bounds.minimum.x + instanceSpacing + .5f) < 1e-5f);
    check(std::abs(view.gpuModel.bounds.maximum.x - instanceSpacing - .5f) < 1e-5f);

    auto image = view.renderAt(imageSize);
    check(image.isValid());
    if (!image.isValid())
        return;

    check(checkInstancesAt(image, view.camera, 0.f) == 3);
    check(view.renderer.lastSceneDraws().draws == 1, "one instanced draw");
    check(view.renderer.lastSceneDraws().instances == 3);
};

// Mirrored instances wind the other way, so they go in a batch of their own
// drawn with the opposite front face; back faces are still culled, so a
// mirrored instance drawn with the wrong one would be missing.
auto tMirroredInstances = test("Instancing/mirroredInstancesKeepTheirFrontFace") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = instancedQuads({1.f, -1.f, -1.f});
    auto view = InstancedView {model, frontCamera()};
    const auto& batches = view.gpuModel.instances[0].instanceBatches;
    check(batches.size() == 2);
    if (batches.size() != 2)
        return;

    check(!batches[0].mirrored && batches[0].count() == 1);
    check(batches[1].mirrored && batches[1].count() == 2);

    auto image = view.renderAt(imageSize);
    check(image.isValid());
    if (!image.isValid())
        return;

    check(checkInstancesAt(image, view.camera, 0.f) == 3);
    check(view.renderer.lastSceneDraws().draws == 2, "one draw per handedness");
    check(view.renderer.lastSceneDraws().instances == 3);

    // A mirrored node flips every batch: the mirrored instances come back to
    // the node's handedness and the others leave it.
    view.nodeWorldMatrices.add(Mat4::scale(Vec3 {-1.f, 1.f, 1.f}));
    auto flipped = view.renderAt(imageSize);
    check(flipped.isValid());
    if (flipped.isValid())
        check(checkInstancesAt(flipped, view.camera, 0.f) == 3);
};

// Lit, with rotated, unevenly scaled and mirrored instances: the instanced
// draws match the same scene drawn once per instance.
auto tInstancedMatchesExpanded =
    test("Instancing/instancedDrawsMatchPerInstanceDraws") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = instancedQuads({1.f, -1.f, 1.f});
    auto& instances = model.nodes[0].instances;
    instances[0].rotation = Quat::fromAxisAngle({0.f, 1.f, 0.f}, 0.6f);
    instances[1].scale = {-1.3f, 0.7f, 1.f};
    instances[2].rotation =
        Quat::fromAxisAngle(normalize(Vec3 {1.f, 1.f, 0.f}), -0.5f);
    instances[2].scale = {0.8f, 1.2f, 2.f};

    auto render = [](const Model& toRender, int expectedDraws)
    {
        auto view = InstancedView {toRender, frontCamera()};
        view.options.unlit = false;
        auto image = view.renderAt(imageSize);
        check(view.renderer.lastSceneDraws().draws == expectedDraws);
        check(view.renderer.lastSceneDraws().instances == 3);
        return image;
    };

    auto instanced = render(model, 2);
    auto expanded = render(expandInstances(model), 3);
    check(instanced.isValid() && expanded.isValid());
    if (!instanced.isValid() || !expanded.isValid())
        return;

    auto comparison = GoldenImages::compareImages(
        instanced, expanded, GoldenImages::Tolerance {}.pixelThreshold);
    check(comparison.passes(GoldenImages::Tolerance {}), comparison.describe());
    check(countPixels(instanced, [](const Color& pixel) { return !isBlack(pixel); })
          > 0);
};

// An animated node world moves every instance with it.
auto tInstancesFollowNode = test("Instancing/instancesFollowAnimatedNode") = []
{
    if (!Device::shared().isValid())
        return;

    auto model = instancedQuads();
    auto view = InstancedView {model, frontCamera()};
    view.nodeWorldMatrices.add(Mat4::fromTRS({0.f, 1.f, 0.f}, {}, {1.f, 1.f, 1.f}));

    auto image = view.renderAt(imageSize);
    check(image.isValid());
    if (!image.isValid())
        return;

    check(checkInstancesAt(image, view.camera, 1.f) == 3);
    check(isBlack(pixelAt(image, view.camera, {0.f, 0.f, 0.f})), "moved off origin");
};

#ifdef BLENDER_SAMPLE_DIRECTORY
auto tSimpleInstancingDraws =
    test("Instancing/simpleInstancingDrawsEveryInstance") = []
{
    if (!Device::shared().isValid())
        return;

    auto result =
        importGltf(FilePath {BLENDER_SAMPLE_DIRECTORY} / "SimpleInstancing.glb");
    check(result.model.has_value(), result.error);
    if (!result.model)
        return;

    auto camera = OrbitCamera {};
    camera.frame(result.model->bounds);
    auto view = InstancedView {*result.model, camera};
    check(view.gpuModel.instances.size() == 1);
    check(view.gpuModel.instances[0].instanceCount() == 125);
    check(length(view.gpuModel.bounds.minimum - result.model->bounds.minimum)
          < 1e-3f);
    check(length(view.gpuModel.bounds.maximum - result.model->bounds.maximum)
          < 1e-3f);

    auto image = view.renderAt(imageSize);
    check(image.isValid());
    if (!image.isValid())
        return;

    auto covered =
        countPixels(image, [](const Color& pixel) { return !isBlack(pixel); });
    check(covered > imageSize * imageSize / 10, "the instance grid covers the view");

    // One primitive, no mirrored instances: one draw for all 125.
    const auto& drawn = view.renderer.lastSceneDraws();
    check(drawn.draws == 1, eacp::Strings::format("{} draws", drawn.draws));
    check(drawn.instances == 125);

    auto expanded = InstancedView {expandInstances(*result.model), camera};
    auto reference = expanded.renderAt(imageSize);
    check(expanded.renderer.lastSceneDraws().draws == 125);
    check(reference.isValid());
    if (!reference.isValid())
        return;

    auto comparison = GoldenImages::compareImages(
        image, reference, GoldenImages::Tolerance {}.pixelThreshold);
    check(comparison.passes(GoldenImages::Tolerance {}), comparison.describe());
};
#endif
