#include "TraceScenes.h"

#include <NanoTest/NanoTest.h>

#include <algorithm>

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
