#include "TraceScenes.h"

#include <EACPModelsBlocks/Focus/FocusMaths.h>
#include <EACPModelsBlocks/Volumetrics/LightShaftPrograms.h>
#include <NanoTest/NanoTest.h>

#include <algorithm>
#include <cmath>
#include <string>

using namespace nano;
using namespace TraceScenes;

namespace TraceTests
{
namespace
{
Vector<Bounds> randomBoxes(int count, std::uint32_t seed)
{
    auto random = std::mt19937 {seed};
    auto boxes = Vector<Bounds> {};

    for (int i = 0; i < count; ++i)
    {
        auto box = Bounds {};
        auto centre = randomPoint(random, 10.f);
        box.include(centre + randomPoint(random, 0.5f));
        box.include(centre + randomPoint(random, 0.5f));
        boxes.add(box);
    }

    return boxes;
}

bool contains(const Bounds& outer, const Bounds& inner)
{
    return outer.minimum.x <= inner.minimum.x && outer.minimum.y <= inner.minimum.y
           && outer.minimum.z <= inner.minimum.z
           && outer.maximum.x >= inner.maximum.x
           && outer.maximum.y >= inner.maximum.y
           && outer.maximum.z >= inner.maximum.z;
}

// Every leaf box holds its primitives and every inner box its children's.
bool boxesNest(const Bvh& bvh, Span<const Bounds> primitives)
{
    for (const auto& node: bvh.nodes)
    {
        if (node.isLeaf())
        {
            for (int i = node.first; i < node.first + node.count; ++i)
                if (!contains(node.bounds, primitives[bvh.order[i]]))
                    return false;
        }
        else if (!contains(node.bounds, bvh.nodes[node.first].bounds)
                 || !contains(node.bounds, bvh.nodes[node.first + 1].bounds))
            return false;
    }

    return true;
}

struct Agreement
{
    int rays = 0;
    int hits = 0;
    int sameHits = 0;
    int sameTriangles = 0;
};

Agreement compareWithBruteForce(const SceneBvh& bvh,
                                const TraceScene& scene,
                                Span<const TraceRay> rays,
                                std::uint32_t mask = 0xffu)
{
    auto agreement = Agreement {};
    auto options = TraceOptions {};
    options.mask = mask;

    for (const auto& ray: rays)
    {
        auto hit = bvh.traceClosest(ray, options);
        auto reference = bruteForceClosest(scene, ray, mask);
        ++agreement.rays;
        agreement.hits += reference.hit ? 1 : 0;
        agreement.sameHits += sameHit(hit, reference) ? 1 : 0;
        agreement.sameTriangles += sameTriangle(hit, reference) ? 1 : 0;
    }

    return agreement;
}

// What WebGPU promises every device, so a kernel inside these runs on any
// adapter without asking for more.
template <typename Kernel>
bool fitsWebGpuDefaultLimits()
{
    using eacp::GPU::BindingKind;

    auto kernel = Kernel {};
    const auto& reflection = kernel.reflection();
    auto countOf = [&](BindingKind kind)
    {
        return reflection.bindings.countIf([&](const auto& binding)
                                           { return binding.kind == kind; });
    };

    return countOf(BindingKind::StorageBuffer) <= 8
           && countOf(BindingKind::StorageTexture) <= 4
           && countOf(BindingKind::Texture) <= 16
           && reflection.workgroupSize.threadCount() <= 256
           && reflection.workgroupSize.x <= 256
           && reflection.threadgroupMemoryBytes <= 16384
           && reflection.uniformBlockSize <= 65536;
}

void moveInstances(TraceScene& scene, float time)
{
    for (int i = 1; i < scene.instances.size(); ++i)
    {
        auto& transform = scene.instances[i].transform;
        transform = Mat4::translation({std::sin(time + static_cast<float>(i)) * 0.7f,
                                       0.3f * time,
                                       std::cos(time * 0.5f) * 0.4f})
                    * transform * Mat4::rotationY(time * 0.3f);
    }
}
} // namespace
} // namespace TraceTests

using namespace TraceTests;

auto tBvhOrder = test("Trace/bvhHoldsEveryPrimitiveOnce") = []
{
    auto boxes = randomBoxes(2000, 3);
    auto bvh = buildBvh(boxes);
    auto order = bvh.order;
    order.sort();

    auto everyOnce = order.size() == boxes.size();

    for (int i = 0; i < order.size() && everyOnce; ++i)
        everyOnce = order[i] == i;

    check(everyOnce);
    check(boxesNest(bvh, boxes));
    check(bvh.depth() <= BvhSettings {}.maxDepth + 1);

    auto leafSizes = true;

    for (const auto& node: bvh.nodes)
        leafSizes = leafSizes && (!node.isLeaf() || node.count <= 4);

    check(leafSizes, "small leaves where the boxes spread out");
};

auto tBvhSah = test("Trace/surfaceAreaBuildBeatsAMedianSplit") = []
{
    auto boxes = randomBoxes(2000, 5);
    auto sah = buildBvh(boxes);
    auto oneBin = BvhSettings {};
    oneBin.bins = 2;
    auto coarse = buildBvh(boxes, oneBin);
    check(bvhCost(sah) < bvhCost(coarse));
};

auto tBvhDepth = test("Trace/bvhNeverOutgrowsTheStack") = []
{
    auto boxes = Vector<Bounds> {};
    auto box = Bounds {};
    box.include(Vec3 {0.f, 0.f, 0.f});
    box.include(Vec3 {1.f, 1.f, 1.f});

    for (int i = 0; i < 5000; ++i)
        boxes.add(box);

    auto bvh = buildBvh(boxes);
    check(bvh.depth() <= traceStackSize - 1, "identical boxes split by count");

    auto random = std::mt19937 {9};
    auto skewed = Vector<Bounds> {};

    for (int i = 0; i < 20000; ++i)
    {
        auto small = Bounds {};
        auto x = std::pow(uniform(random, 0.f, 1.f), 12.f) * 1000.f;
        small.include(Vec3 {x, 0.f, 0.f});
        small.include(Vec3 {x + 1e-3f, 1e-3f, 1e-3f});
        skewed.add(small);
    }

    check(buildBvh(skewed).depth() <= traceStackSize - 1);
};

auto tBvhRefit = test("Trace/refitContainsMovedPrimitives") = []
{
    auto boxes = randomBoxes(500, 4);
    auto bvh = buildBvh(boxes);

    for (auto& box: boxes)
    {
        box.minimum = box.minimum + Vec3 {1.f, -2.f, 0.5f};
        box.maximum = box.maximum + Vec3 {1.5f, -2.f, 0.5f};
    }

    check(!boxesNest(bvh, boxes));
    refitBvh(bvh, boxes);
    check(boxesNest(bvh, boxes));
};

auto tClosest = test("Trace/closestHitsMatchBruteForce") = []
{
    auto scene = mixedScene();
    auto bvh = SceneBvh {};
    bvh.build(scene);
    auto rays = randomRays(3000);
    auto agreement = compareWithBruteForce(bvh, scene, rays);

    check(agreement.hits > agreement.rays / 3, "most rays reach something");
    check(agreement.sameHits == agreement.rays);
    check(agreement.sameTriangles >= agreement.rays - 3,
          "the same triangle, but for an edge two of them share");
};

auto tNormals = test("Trace/hitsReportWorldNormalsAndBarycentrics") = []
{
    auto scene = TraceScene {};
    scene.meshes.add(boxMesh());
    auto instance = TraceInstance {};
    instance.transform = Mat4::translation({0.f, 1.f, 0.f}) * Mat4::rotationY(0.5f)
                         * Mat4::scale(Vec3 {2.f, 1.f, 1.f});
    instance.id = 42;
    scene.instances.add(instance);

    auto bvh = SceneBvh {};
    bvh.build(scene);

    auto ray = TraceRay {};
    ray.origin = {0.f, 5.f, 0.f};
    ray.direction = {0.f, -1.f, 0.f};
    auto hit = bvh.traceClosest(ray);

    check(hit.isHit());
    check(std::abs(hit.distance - 3.5f) < 1e-4f, "the top face at y = 1.5");
    check(hit.normal.y > 0.999f, "facing up");
    check(hit.instanceId() == 42);
    check(hit.u >= 0.f && hit.v >= 0.f && hit.u + hit.v <= 1.f);

    const auto& mesh = scene.meshes[0];
    auto corner = [&](int c)
    {
        auto index = static_cast<int>(mesh.indices[hit.triangleIndex() * 3 + c]);
        return transformPoint(instance.transform, mesh.positions[index]);
    };
    auto point =
        corner(0) * (1.f - hit.u - hit.v) + corner(1) * hit.u + corner(2) * hit.v;
    auto expected = ray.origin + ray.direction * hit.distance;
    check(length(point - expected) < 1e-4f, "u and v weight the second and third");

    auto side = TraceRay {};
    side.origin = {5.f, 1.f, 0.f};
    side.direction = {-1.f, 0.f, 0.f};
    auto sideHit = bvh.traceClosest(side);
    check(sideHit.isHit());
    auto frontFace = Vec3 {std::sin(0.5f), 0.f, std::cos(0.5f)};
    check(length(sideHit.normal - frontFace) < 1e-4f,
          "the stretched box's +z face, turned with it");
};

auto tAny = test("Trace/anyHitAgreesWithClosestHit") = []
{
    auto scene = mixedScene();
    auto bvh = SceneBvh {};
    bvh.build(scene);
    auto agree = true;

    for (const auto& ray: randomRays(2000, 21))
        agree = agree && bvh.traceAny(ray) == bvh.traceClosest(ray).isHit();

    check(agree);
};

auto tMask = test("Trace/masksHideInstances") = []
{
    auto scene = mixedScene();
    auto bvh = SceneBvh {};
    bvh.build(scene);
    auto rays = randomRays(1500, 31);

    for (auto mask: {1u, 2u, 4u, 6u})
    {
        auto agreement = compareWithBruteForce(bvh, scene, rays, mask);
        check(agreement.sameHits == agreement.rays);
    }

    auto options = TraceOptions {};
    options.mask = 8u;
    auto none = true;

    for (const auto& ray: rays)
        none = none && !bvh.traceClosest(ray, options).isHit();

    check(none, "no instance carries bit 8");
};

auto tRefitInstances = test("Trace/movedInstancesAreRefitted") = []
{
    auto scene = mixedScene();
    auto bvh = SceneBvh {};
    bvh.build(scene);
    auto nodesBefore = bvh.nodeCount();
    auto rays = randomRays(2000, 41);

    for (int frame = 1; frame <= 3; ++frame)
    {
        moveInstances(scene, static_cast<float>(frame) * 0.4f);
        check(bvh.updateInstances(scene.instances));
        check(bvh.nodeCount() == nodesBefore, "refitted, not rebuilt");

        auto agreement = compareWithBruteForce(bvh, scene, rays);
        check(agreement.sameHits == agreement.rays);
    }

    auto fewer = scene.instances;
    fewer.pop_back();
    check(!bvh.updateInstances(fewer), "a different set of instances is refused");
};

auto tRefitMesh = test("Trace/deformedMeshesAreRefitted") = []
{
    auto scene = mixedScene();
    auto bvh = SceneBvh {};
    bvh.build(scene);
    auto rays = randomRays(2000, 51);

    auto& sphere = scene.meshes[2];

    for (auto& position: sphere.positions)
        position = position * Vec3 {1.4f, 0.6f, 1.f} + Vec3 {0.f, 0.3f, 0.f};

    check(bvh.updateMeshPositions(2, sphere.positions));
    auto agreement = compareWithBruteForce(bvh, scene, rays);
    check(agreement.sameHits == agreement.rays);
};

auto tEmpty = test("Trace/anEmptySceneMissesEverything") = []
{
    auto bvh = SceneBvh {};
    bvh.build({});
    check(bvh.topLevelRoot() == -1);

    auto scene = TraceScene {};
    scene.meshes.add({});
    scene.instances.add({});
    bvh.build(scene);
    check(bvh.topLevelRoot() == -1, "a mesh without triangles places nothing");

    auto missed = true;

    for (const auto& ray: randomRays(50))
        missed = missed && !bvh.traceClosest(ray).isHit() && !bvh.traceAny(ray);

    check(missed);
};

auto tInactive = test("Trace/inactiveRaysMiss") = []
{
    auto bvh = SceneBvh {};
    bvh.build(mixedScene());

    auto ray = TraceRay {};
    ray.origin = {0.f, 6.f, 0.f};
    ray.direction = {0.f, -1.f, 0.f};
    check(bvh.traceClosest(ray).isHit());

    ray.tMax = -1.f;
    check(!bvh.traceClosest(ray).isHit());
    check(!bvh.traceAny(ray));
};

auto tLimits = test("Trace/kernelsFitWebGpuDefaultLimits") = []
{
    check(fitsWebGpuDefaultLimits<ClosestHitKernel>());
    check(fitsWebGpuDefaultLimits<AnyHitKernel>());
    check(fitsWebGpuDefaultLimits<CameraRayKernel>());
    check(fitsWebGpuDefaultLimits<TemporalAccumulationKernel>());
    check(fitsWebGpuDefaultLimits<AtrousKernel>());
    check(fitsWebGpuDefaultLimits<SignalToTextureKernel>());
    check(fitsWebGpuDefaultLimits<TraceCompositeKernel>());
    check(fitsWebGpuDefaultLimits<GBufferSurfaceKernel>());
    check(fitsWebGpuDefaultLimits<HitSurfaceKernel>());
    check(fitsWebGpuDefaultLimits<OcclusionRayKernel>());
    check(fitsWebGpuDefaultLimits<ShadowRayKernel>());
    check(fitsWebGpuDefaultLimits<ReflectionRayKernel>());
    check(fitsWebGpuDefaultLimits<ReflectionShadingKernel>());
    check(fitsWebGpuDefaultLimits<VisibilityResolveKernel>());
    check(fitsWebGpuDefaultLimits<RadianceResolveKernel>());
    check(fitsWebGpuDefaultLimits<TracedLightingComposeKernel>());
};

auto tCamera = test("Trace/cameraRaysCoverTheView") = []
{
    auto camera = TraceCamera::lookAt(
        {0.f, 0.f, 5.f}, {0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, 0.8f, 2.f);
    auto centre = camera.rayThrough(50, 25, 101, 51);
    check(length(centre.direction - Vec3 {0.f, 0.f, -1.f}) < 1e-5f);

    auto topLeft = camera.rayThrough(0, 0, 100, 50);
    check(topLeft.direction.x < 0.f && topLeft.direction.y > 0.f);
    check(std::abs(length(topLeft.direction) - 1.f) < 1e-5f);
};

auto tFromView = test("Trace/aViewMatrixGivesTheLookAtCamera") = []
{
    auto eye = Vec3 {2.f, 1.5f, 4.f};
    auto target = Vec3 {0.f, 0.5f, 0.f};
    auto up = Vec3 {0.f, 1.f, 0.f};
    auto expected = TraceCamera::lookAt(eye, target, up, 0.7f, 1.5f);
    auto camera = TraceCamera::fromView(Mat4::lookAt(eye, target, up), 0.7f, 1.5f);

    check(length(camera.eye - expected.eye) < 1e-4f);
    check(length(camera.forward - expected.forward) < 1e-4f);
    check(length(camera.right - expected.right) < 1e-4f);
    check(length(camera.up - expected.up) < 1e-4f);
};

auto tRandom = test("TraceSampling/randomNumbersAreUnitAndVaried") = []
{
    auto sum = 0.f;
    auto inRange = true;
    constexpr auto count = 4096;

    for (int i = 0; i < count; ++i)
    {
        auto pair = traceRandomPair(static_cast<std::uint32_t>(i), 3, 7);
        inRange = inRange && pair.first >= 0.f && pair.first < 1.f
                  && pair.second >= 0.f && pair.second < 1.f;
        sum += pair.first + pair.second;
    }

    check(inRange);
    check(std::abs(sum / (2.f * count) - 0.5f) < 0.02f, "a mean near a half");

    auto stream = traceRandomPair(5, 3, 7, 1);
    auto main = traceRandomPair(5, 3, 7, 0);
    check(stream.first != main.first, "streams differ");
};

auto tFrame = test("TraceSampling/tangentFramesAreOrthonormal") = []
{
    auto random = std::mt19937 {11u};
    auto worst = 0.f;

    for (int i = 0; i < 500; ++i)
    {
        auto normal = normalize(randomPoint(random, 1.f) + Vec3 {0.f, 0.f, 1e-3f});
        auto frame = tangentFrameOf(normal);
        worst = std::max({worst,
                          std::abs(length(frame.tangent) - 1.f),
                          std::abs(length(frame.bitangent) - 1.f),
                          std::abs(dot(frame.tangent, normal)),
                          std::abs(dot(frame.bitangent, normal)),
                          std::abs(dot(frame.tangent, frame.bitangent))});

        auto local = Vec3 {0.3f, -0.2f, 0.9f};
        worst = std::max(worst, length(frame.toLocal(frame.toWorld(local)) - local));
    }

    check(worst < 1e-4f);
};

auto tCosine = test("TraceSampling/cosineSamplesCoverTheHemisphere") = []
{
    auto meanCosine = 0.f;
    auto allAbove = true;
    constexpr auto count = 4096;

    for (int i = 0; i < count; ++i)
    {
        auto pair = traceRandomPair(static_cast<std::uint32_t>(i), 0, 0);
        auto direction = sampleCosineHemisphere(pair.first, pair.second);
        allAbove = allAbove && direction.z >= 0.f
                   && std::abs(length(direction) - 1.f) < 1e-4f;
        meanCosine += direction.z;
    }

    check(allAbove);
    // The mean cosine of a cosine-weighted hemisphere is 2/3.
    check(std::abs(meanCosine / count - 2.f / 3.f) < 0.02f);
};

auto tGgx = test("TraceSampling/visibleNormalsFaceTheViewer") = []
{
    auto view = normalize(Vec3 {0.6f, 0.f, 0.8f});
    auto allValid = true;
    auto spreadSmooth = 0.f;
    auto spreadRough = 0.f;
    constexpr auto count = 1024;

    for (int i = 0; i < count; ++i)
    {
        auto pair = traceRandomPair(static_cast<std::uint32_t>(i), 1, 2);
        auto smooth = sampleGgxVisibleNormal(view, 0.05f, pair.first, pair.second);
        auto rough = sampleGgxVisibleNormal(view, 0.8f, pair.first, pair.second);
        allValid = allValid && smooth.z > 0.f && rough.z > 0.f
                   && dot(smooth, view) >= -1e-4f && dot(rough, view) >= -1e-4f
                   && std::abs(length(rough) - 1.f) < 1e-3f;
        spreadSmooth += 1.f - smooth.z;
        spreadRough += 1.f - rough.z;
    }

    check(allValid, "above the surface and facing the view");
    check(spreadSmooth < spreadRough * 0.2f,
          "a smooth surface stays near its normal");
};

auto tCone = test("TraceSampling/coneSamplesStayInsideTheCone") = []
{
    auto cosMax = std::cos(0.2f);
    auto inside = true;

    for (int i = 0; i < 1024; ++i)
    {
        auto pair = traceRandomPair(static_cast<std::uint32_t>(i), 0, 1);
        auto direction = sampleUniformCone(cosMax, pair.first, pair.second);
        inside = inside && direction.z >= cosMax - 1e-5f
                 && std::abs(length(direction) - 1.f) < 1e-4f;
    }

    check(inside);
};

auto tDisk = test("TraceSampling/diskSamplesStayInsideTheDisk") = []
{
    auto inside = true;
    auto farthest = 0.f;

    for (int i = 0; i < 1024; ++i)
    {
        auto pair = traceRandomPair(static_cast<std::uint32_t>(i), 0, 2);
        auto point = sampleConcentricDisk(pair.first, pair.second);
        auto radius = std::sqrt(point.x * point.x + point.y * point.y);
        inside = inside && radius <= 1.f + 1e-5f;
        farthest = std::max(farthest, radius);
    }

    check(inside);
    check(farthest > 0.9f, "the samples reach the rim");
};

auto tReflect = test("TraceSampling/reflectionMirrorsAboutTheNormal") = []
{
    auto reflected = reflectAbout(normalize(Vec3 {1.f, -1.f, 0.f}), {0.f, 1.f, 0.f});
    check(length(reflected - normalize(Vec3 {1.f, 1.f, 0.f})) < 1e-5f);
};

auto tTier = test("RayTracingTier/theWebTracesLess") = []
{
    check(chooseRayTracingProfile(true) == RayTracingProfile::Reduced);
    check(chooseRayTracingProfile(false) == RayTracingProfile::Full);

    auto full = makeRayTracingTier(RayTracingProfile::Full);
    auto reduced = makeRayTracingTier(RayTracingProfile::Reduced);
    check(full.resolutionScale == 1.f && full.bounces == 1);
    check(reduced.resolutionScale < full.resolutionScale);
    check(reduced.occlusionRaysPerPixel <= full.occlusionRaysPerPixel);
    check(reduced.reflectionRoughnessCutoff <= full.reflectionRoughnessCutoff);

    auto expected = makeRayTracingTier(chooseRayTracingProfile(isWebPlatform()));
    check(chooseRayTracingTier() == expected);
};

auto tGrid = test("RayTracingTier/theGridScalesWithTheTier") = []
{
    auto tier = RayTracingTier {};
    check(traceGridSize(1920, 1080, tier) == TraceGridSize {1920, 1080});

    tier.resolutionScale = 0.5f;
    check(traceGridSize(1920, 1080, tier) == TraceGridSize {960, 540});
    check(traceGridSize(1, 1, tier) == TraceGridSize {1, 1});
};

auto tFittedGrid = test("RayTracingTier/theGridFitsTheSmallestBinding") = []
{
    auto full = makeRayTracingTier(RayTracingProfile::Full);
    auto reduced = makeRayTracingTier(RayTracingProfile::Reduced);
    auto bytesOf = [](const TraceGridSize& grid, const RayTracingTier& tier)
    {
        return static_cast<std::int64_t>(grid.pixels())
               * largestTraceBytesPerPixel(tier);
    };

    check(largestTraceBytesPerPixel(full) == 3 * 32);

    auto small = TraceGridSize {1280, 720};
    check(fitTraceGrid(small, full) == small);

    auto reducedWeb = traceGridSize(1920, 1080, reduced);
    check(fitTraceGrid(reducedWeb, reduced) == reducedWeb);

    auto large = traceGridSize(3840, 2160, full);
    auto fitted = fitTraceGrid(large, full);
    check(bytesOf(large, full) > maxTraceBindingBytes);
    check(bytesOf(fitted, full) <= maxTraceBindingBytes);
    check(bytesOf(fitted, full) > maxTraceBindingBytes * 9 / 10);
    check(std::abs(static_cast<float>(fitted.width) / fitted.height - 16.f / 9.f)
          < 0.01f);
};

auto tChosenLights = test("TraceLights/rectLightsAndCastersAreTraced") = []
{
    auto lights = Vector<PunctualLight> {};
    auto quiet = makePointLight({0.f, 2.f, 0.f});
    quiet.castsShadows = false;
    lights.add(quiet);
    lights.add(makeRectLight({0.f, 3.f, 0.f}, {}, 1.f, 1.f));
    lights.add(makeSunLight({0.f, -1.f, 0.f}));
    lights.add(makeSpotLight({1.f, 2.f, 0.f}, {}));
    lights.add(makePointLight({-1.f, 2.f, 0.f}));

    auto chosen = chooseTracedShadowLights(
        Span<const PunctualLight>(lights.data(), lights.size()));
    check(chosen[0] == 1 && chosen[1] == 2 && chosen[2] == 3);

    auto rectLast =
        Vector<PunctualLight> {lights[3], lights[2], lights[4], lights[1]};
    auto chosenRectLast = chooseTracedShadowLights(
        Span<const PunctualLight>(rectLast.data(), rectLast.size()));
    check(chosenRectLast[0] == 3 && chosenRectLast[1] == 0 && chosenRectLast[2] == 1,
          "rect lights, which no map shadows, come first");

    auto records =
        traceLightRecords(Span<const PunctualLight>(lights.data(), lights.size()));
    check(records.size() == lights.size() * traceLightRecordCount);
    check(records[2 * traceLightRecordCount + 1].w > 0.f,
          "a sun without a size gets the real sun's");
};

auto tCoc = test("DepthOfField/circleOfConfusionGrowsAwayFromFocus") = []
{
    auto settings = DepthOfFieldSettings {};
    settings.focusDistance = 4.f;
    settings.maxRadiusPixels = 1000.f;
    auto scale = circleOfConfusionScale(settings, 1080);

    // 50 mm f/2.8 focused at 4 m: an aperture radius of 8.9 mm, magnified
    // 0.05 / 3.95 and mapped from 24 mm of sensor to 1080 pixels.
    auto expected = 0.5f * (0.05f / 2.8f) * 0.05f / 3.95f * 1080.f / 0.024f;
    check(std::abs(scale - expected) < expected * 1e-3f);

    check(std::abs(circleOfConfusion(4.f, scale, settings)) < 1e-5f,
          "sharp at focus");
    check(circleOfConfusion(2.f, scale, settings) < 0.f, "negative in front");
    check(circleOfConfusion(8.f, scale, settings) > 0.f, "positive behind");
    check(circleOfConfusion(1000.f, scale, settings)
              > circleOfConfusion(8.f, scale, settings),
          "growing toward the far blur");
    check(std::abs(circleOfConfusion(1e6f, scale, settings) - scale) < scale * 1e-3f,
          "the far blur approaches the scale");

    settings.maxRadiusPixels = 4.f;
    check(circleOfConfusion(0.5f, scale, settings) == -4.f, "clamped in front");
};

auto tPhase = test("LightShafts/henyeyGreensteinIsNormalisedAndForward") = []
{
    for (auto g: {0.f, 0.4f, -0.3f, 0.8f})
    {
        constexpr auto steps = 4000;
        auto integral = 0.0;

        for (int i = 0; i < steps; ++i)
        {
            auto cosTheta = -1.f + (static_cast<float>(i) + 0.5f) * 2.f / steps;
            integral += henyeyGreenstein(cosTheta, g) * (2.f / steps);
        }

        // Over the sphere: 2 pi times the integral over cos theta.
        check(std::abs(integral * 2.0 * std::numbers::pi - 1.0) < 1e-2,
              "phase " + std::to_string(g) + " integrates to one");
    }

    check(henyeyGreenstein(1.f, 0.4f) > henyeyGreenstein(-1.f, 0.4f));
};
