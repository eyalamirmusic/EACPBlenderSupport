#include "TraceScenes.h"

#include <NanoTest/NanoTest.h>

#include <algorithm>
#include <cmath>

// The compute back end on the device, ray for ray against SceneBvh's CPU walk
// of the same records, and the denoiser on a known signal. Each case skips
// without a device.
using namespace nano;
using namespace TraceScenes;
using eacp::GPU::Buffer;
using eacp::GPU::BufferUsage;
using eacp::GPU::Device;

namespace TraceDeviceTests
{
namespace
{
template <typename T>
Buffer storageOf(const Vector<T>& values)
{
    return Device::shared().makeBuffer(values, BufferUsage::Storage);
}

template <typename T>
Vector<T> readBack(const Buffer& buffer, int count)
{
    auto values = Vector<T>(count);
    buffer.read(values.data(), static_cast<std::int64_t>(sizeof(T)) * count);
    return values;
}

Vector<Vec4> filled(int count, const Vec4& value)
{
    auto values = Vector<Vec4> {};
    values.resize(count, value);
    return values;
}

template <typename Record>
void recordAndWait(Record&& record)
{
    auto commands = Device::shared().makeCommandBuffer();

    {
        auto pass = commands.beginCompute();
        record(pass);
    }

    commands.commit();
}

Vector<TraceHit> traceOnDevice(Tracer& tracer,
                               const Vector<TraceRay>& rays,
                               const TraceOptions& options = {})
{
    auto rayBuffer = storageOf(rays);
    auto results = Device::shared().makeBuffer(
        traceResultBytes(TraceQuery::ClosestHit, rays.size()), BufferUsage::Storage);

    recordAndWait(
        [&](auto& pass)
        {
            tracer.trace(pass,
                         TraceQuery::ClosestHit,
                         {&rayBuffer, rays.size()},
                         results,
                         options);
        });

    return readBack<TraceHit>(results, rays.size());
}

Vector<float> visibilityOnDevice(Tracer& tracer, const Vector<TraceRay>& rays)
{
    auto rayBuffer = storageOf(rays);
    auto results = Device::shared().makeBuffer(
        traceResultBytes(TraceQuery::AnyHit, rays.size()), BufferUsage::Storage);

    recordAndWait(
        [&](auto& pass)
        {
            tracer.trace(
                pass, TraceQuery::AnyHit, {&rayBuffer, rays.size()}, results);
        });

    return readBack<float>(results, rays.size());
}

struct Comparison
{
    int rays = 0;
    int hits = 0;
    int sameHits = 0;
    int sameTriangles = 0;
    int sameNormals = 0;
};

Comparison compareWithCpu(const SceneBvh& bvh,
                          const Vector<TraceRay>& rays,
                          const Vector<TraceHit>& hits,
                          const TraceOptions& options = {})
{
    auto comparison = Comparison {};

    for (int i = 0; i < rays.size(); ++i)
    {
        auto expected = bvh.traceClosest(rays[i], options);
        const auto& actual = hits[i];
        ++comparison.rays;
        comparison.hits += expected.isHit() ? 1 : 0;

        auto sameStatus = expected.isHit() == actual.isHit();
        auto closeDistance = std::abs(expected.distance - actual.distance)
                             <= 1e-3f * std::max(1.f, std::abs(expected.distance));
        comparison.sameHits += sameStatus && closeDistance ? 1 : 0;

        auto sameTriangle = expected.triangle == actual.triangle
                            && expected.instance == actual.instance
                            && std::abs(expected.u - actual.u) < 1e-3f
                            && std::abs(expected.v - actual.v) < 1e-3f;
        comparison.sameTriangles += sameTriangle ? 1 : 0;
        comparison.sameNormals +=
            length(expected.normal - actual.normal) < 1e-3f ? 1 : 0;
    }

    return comparison;
}

// Allows a ray or two that grazes an edge, where float rounding on two
// devices may land on either triangle.
bool nearlyAll(int agreeing, int total)
{
    return agreeing >= total - std::max(2, total / 1000);
}

void moveInstances(TraceScene& scene, float time)
{
    for (int i = 1; i < scene.instances.size(); ++i)
    {
        auto& transform = scene.instances[i].transform;
        transform =
            Mat4::translation(
                {std::sin(time + static_cast<float>(i)) * 0.5f, 0.2f * time, 0.f})
            * transform * Mat4::rotationX(time * 0.4f);
    }
}

float luminanceAt(const Vector<Vec4>& pixels, int width, int x, int y)
{
    return pixels[y * width + x].x;
}

float spreadOf(const Vector<Vec4>& pixels, int width, int x0, int x1, int y0, int y1)
{
    auto sum = 0.f;
    auto squares = 0.f;
    auto count = 0.f;

    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            auto value = luminanceAt(pixels, width, x, y);
            sum += value;
            squares += value * value;
            count += 1.f;
        }

    auto mean = sum / count;
    return std::sqrt(std::max(squares / count - mean * mean, 0.f));
}

float meanOf(const Vector<Vec4>& pixels, int width, int x0, int x1, int y0, int y1)
{
    auto sum = 0.f;
    auto count = 0.f;

    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            sum += luminanceAt(pixels, width, x, y);
            count += 1.f;
        }

    return sum / count;
}
} // namespace
} // namespace TraceDeviceTests

using namespace TraceDeviceTests;

#if defined(__EMSCRIPTEN__)
// On the web this suite only runs as a page with WebGPU, so a case skipping
// for want of a device would hide that the kernels never ran there.
auto tWebDevice = test("TraceDevice/theWebPageHasADevice") = []
{ check(Device::shared().isValid()); };
#endif

auto tDeviceClosest = test("TraceDevice/closestHitsMatchTheCpu") = []
{
    if (!Device::shared().isValid())
        return;

    auto tracer = ComputeTracer {};
    auto scene = mixedScene();
    check(tracer.setScene(scene));

    auto rays = randomRays(4096);
    auto hits = traceOnDevice(tracer, rays);
    check(tracer.isReady());

    auto comparison = compareWithCpu(tracer.bvh(), rays, hits);
    check(comparison.hits > comparison.rays / 3);
    check(nearlyAll(comparison.sameHits, comparison.rays));
    check(nearlyAll(comparison.sameTriangles, comparison.rays));
    check(nearlyAll(comparison.sameNormals, comparison.rays));
};

auto tDeviceAny = test("TraceDevice/anyHitsMatchTheCpu") = []
{
    if (!Device::shared().isValid())
        return;

    auto tracer = ComputeTracer {};
    check(tracer.setScene(mixedScene()));

    auto rays = randomRays(4096, 23);
    auto visibility = visibilityOnDevice(tracer, rays);
    auto agreeing = 0;
    auto blocked = 0;

    for (int i = 0; i < rays.size(); ++i)
    {
        auto expected = tracer.bvh().traceAny(rays[i]) ? 0.f : 1.f;
        agreeing += visibility[i] == expected ? 1 : 0;
        blocked += expected == 0.f ? 1 : 0;
    }

    check(blocked > rays.size() / 3);
    check(nearlyAll(agreeing, rays.size()));
};

auto tDeviceMask = test("TraceDevice/masksHideInstances") = []
{
    if (!Device::shared().isValid())
        return;

    auto tracer = ComputeTracer {};
    check(tracer.setScene(mixedScene()));

    auto options = TraceOptions {};
    options.mask = 2u;
    auto rays = randomRays(2048, 29);
    auto hits = traceOnDevice(tracer, rays, options);
    auto comparison = compareWithCpu(tracer.bvh(), rays, hits, options);
    check(nearlyAll(comparison.sameTriangles, comparison.rays));

    auto hitOtherMask = false;

    for (const auto& hit: hits)
        hitOtherMask =
            hitOtherMask || (hit.isHit() && (hit.instanceId() - 100) % 3 != 1);

    check(!hitOtherMask, "only the instances carrying bit 2");
};

auto tDeviceRefit = test("TraceDevice/refittedInstancesMatchTheCpu") = []
{
    if (!Device::shared().isValid())
        return;

    auto tracer = ComputeTracer {};
    auto scene = mixedScene();
    check(tracer.setScene(scene));
    auto rays = randomRays(2048, 37);

    for (int frame = 1; frame <= 2; ++frame)
    {
        moveInstances(scene, static_cast<float>(frame) * 0.5f);
        check(tracer.updateInstances(scene.instances));

        auto hits = traceOnDevice(tracer, rays);
        auto comparison = compareWithCpu(tracer.bvh(), rays, hits);
        check(nearlyAll(comparison.sameTriangles, comparison.rays));

        auto references = 0;

        for (int i = 0; i < rays.size(); ++i)
            references +=
                sameHit(hits[i], bruteForceClosest(scene, rays[i])) ? 1 : 0;

        check(nearlyAll(references, rays.size()), "and the moved scene itself");
    }
};

auto tDeviceEmpty = test("TraceDevice/anEmptySceneMisses") = []
{
    if (!Device::shared().isValid())
        return;

    auto tracer = ComputeTracer {};
    check(tracer.setScene({}));

    auto hits = traceOnDevice(tracer, randomRays(256));
    auto missed = true;

    for (const auto& hit: hits)
        missed = missed && !hit.isHit() && hit.triangle == -1.f;

    check(missed);
};

auto tMakeTracer = test("TraceDevice/theComputeBackEndIsPreferredForNow") = []
{
    if (!Device::shared().isValid())
    {
        check(!isTraceBackendSupported(TraceBackend::Compute));
        return;
    }

    check(preferredTraceBackend() == TraceBackend::Compute);
    check(!isTraceBackendSupported(TraceBackend::RayQuery));
    check(makeTracer(TraceBackend::RayQuery) == nullptr);

    auto tracer = makeTracer();
    check(tracer != nullptr && tracer->backend() == TraceBackend::Compute);
};

auto tCameraKernel = test("TraceDevice/cameraRaysMatchTheCpu") = []
{
    if (!Device::shared().isValid())
        return;

    auto width = 37;
    auto height = 21;
    auto camera = TraceCamera::lookAt(
        {1.f, 2.f, 6.f}, {0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, 0.9f, 1.6f);

    auto kernel = CameraRayKernel {};
    kernel.prepare();
    check(kernel.isValid());

    auto rays = Device::shared().makeBuffer(
        static_cast<std::int64_t>(sizeof(TraceRay)) * width * height,
        BufferUsage::Storage);
    kernel.rays = rays;
    kernel.setCamera(camera);
    recordAndWait([&](auto& pass) { pass.dispatch(kernel, width, height); });

    auto written = readBack<TraceRay>(rays, width * height);
    auto agree = true;

    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            auto expected = camera.rayThrough(x, y, width, height);
            const auto& actual = written[y * width + x];
            agree = agree && length(expected.origin - actual.origin) < 1e-5f
                    && length(expected.direction - actual.direction) < 1e-4f;
        }

    check(agree);
};

auto tDenoise = test("TraceDevice/denoiserSmoothsNoiseAndKeepsEdges") = []
{
    if (!Device::shared().isValid())
        return;

    constexpr auto width = 64;
    constexpr auto height = 32;
    auto random = std::mt19937 {5};
    auto signal = Vector<Vec4> {};
    auto guide = Vector<Vec4> {};

    // The left half faces up at 0.25, the right half sideways at 0.75, each
    // with noise; the top rows are empty.
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            auto left = x < width / 2;
            auto value = (left ? 0.25f : 0.75f) + uniform(random, -0.2f, 0.2f);
            signal.add({value, value, value, 1.f});

            if (y < 4)
                guide.add({0.f, 0.f, 0.f, -1.f});
            else
                guide.add(left ? Vec4 {0.f, 1.f, 0.f, 5.f}
                               : Vec4 {1.f, 0.f, 0.f, 5.f});
        }

    auto signalBuffer = storageOf(signal);
    auto guideBuffer = storageOf(guide);
    auto denoiser = TraceDenoiser {};
    check(denoiser.resize(width, height));

    recordAndWait([&](auto& pass)
                  { denoiser.denoise(pass, signalBuffer, guideBuffer, 1); });

    check(denoiser.result() != nullptr && denoiser.resultBuffer() != nullptr);

    if (denoiser.resultBuffer() == nullptr)
        return;

    auto output = readBack<Vec4>(*denoiser.resultBuffer(), width * height);
    auto inputSpread = spreadOf(signal, width, 4, 28, 8, 28);
    auto outputSpread = spreadOf(output, width, 4, 28, 8, 28);
    check(outputSpread < inputSpread * 0.4f, "the noise mostly gone");

    auto leftMean = meanOf(output, width, 4, 28, 8, 28);
    auto rightMean = meanOf(output, width, 36, 60, 8, 28);
    check(std::abs(leftMean - 0.25f) < 0.05f);
    check(std::abs(rightMean - 0.75f) < 0.05f);

    auto edgeLeft = meanOf(output, width, 31, 32, 8, 28);
    auto edgeRight = meanOf(output, width, 32, 33, 8, 28);
    check(edgeRight - edgeLeft > 0.35f, "the two surfaces not blended at the edge");

    auto emptyKept = true;

    for (int x = 0; x < width; ++x)
        emptyKept = emptyKept && output[x].x == signal[x].x;

    check(emptyKept, "an empty pixel passes through");
};

auto tAccumulate = test("TraceDevice/historyAccumulatesWhileTheSurfaceStays") = []
{
    if (!Device::shared().isValid())
        return;

    constexpr auto width = 16;
    constexpr auto height = 16;
    auto guide = filled(width * height, {0.f, 0.f, 1.f, 2.f});
    auto guideBuffer = storageOf(guide);
    auto denoiser = TraceDenoiser {};
    check(denoiser.resize(width, height));

    auto settings = TraceDenoiserSettings {};
    settings.iterations = 0;

    for (int frame = 0; frame < 4; ++frame)
    {
        auto value = frame % 2 == 0 ? 1.f : 0.f;
        auto signal = storageOf(filled(width * height, {value, value, value, 1.f}));
        recordAndWait([&](auto& pass)
                      { denoiser.denoise(pass, signal, guideBuffer, 1, settings); });
    }

    auto output = readBack<Vec4>(*denoiser.resultBuffer(), width * height);
    check(std::abs(output[0].x - 0.5f) < 1e-3f, "the mean of four frames");
    check(std::abs(output[0].w - 4.f) < 1e-3f, "four frames of history");

    denoiser.reset();
    auto fresh = storageOf(filled(width * height, {1.f, 1.f, 1.f, 1.f}));
    recordAndWait([&](auto& pass)
                  { denoiser.denoise(pass, fresh, guideBuffer, 1, settings); });
    output = readBack<Vec4>(*denoiser.resultBuffer(), width * height);
    check(std::abs(output[0].x - 1.f) < 1e-3f, "reset forgets");
};
