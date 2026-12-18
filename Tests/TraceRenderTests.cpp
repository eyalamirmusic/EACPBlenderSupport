#include "GoldenImages.h"
#include "TraceScenes.h"

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/GPU/Codegen/PackedScalars.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

// Ray-traced ambient occlusion of a small scene, start to finish on the
// compute back end: camera rays, closest hits, hemisphere rays from each hit,
// any-hit visibility, the denoiser over a few frames, and the composite onto
// a lambert-shaded picture of the same hits. Compared with
// Goldens/<family>/TraceAmbientOcclusion.png where this backend has one.
using namespace nano;
using namespace TraceScenes;
using namespace eacp::GPU;

namespace TraceRenderTests
{
namespace
{
constexpr auto imageWidth = 240;
constexpr auto imageHeight = 160;
constexpr auto samplesPerPixel = 4;
constexpr auto frames = 4;
constexpr auto occlusionRadius = 1.5f;

UInt hashOf(const UInt& value)
{
    auto state = value * 747796405u + 2891336453u;
    auto word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

Float unitFloat(const UInt& bits)
{
    return toFloat(bits >> 8u) * (1.f / 16777216.f);
}

// The hit's normal turned toward the ray that found it.
Float3 facingNormal(const Float3& normal, const Float3& direction)
{
    return select(dot(normal, direction) > 0.f, -normal, normal);
}

// samplesPerPixel cosine-weighted rays over each hit's hemisphere, from the
// primary rays and their closest hits, inactive where the pixel hit nothing.
struct OcclusionRayKernel final : ComputeProgram
{
    OcclusionRayKernel() { compile(); }

    void define() override
    {
        auto i = threadId();
        auto pixel = i / unsignedInteger(samplesPerPixel);
        auto sample = i - pixel * unsignedInteger(samplesPerPixel);
        auto hit = hits.read4(pixel * 2u);
        auto origin = primary.read4(pixel * 2u).xyz();
        auto direction = primary.read4(pixel * 2u + 1u).xyz();
        auto normal = facingNormal(hit.xyz(), direction);
        auto point = origin + direction * hit.w() + normal * 1e-3f;

        auto seed = hashOf(pixel * 9781u + sample * 6271u + frame * 26699u);
        auto u1 = unitFloat(seed);
        auto u2 = unitFloat(hashOf(seed));
        auto radius = sqrt(u1);
        auto angle = u2 * 6.2831853f;
        auto lift = sqrt(max(1.f - u1, 0.f));

        auto sign = select(normal.z() >= 0.f, constant(1.f), -1.f);
        auto a = -1.f / (sign + normal.z());
        auto b = normal.x() * normal.y() * a;
        auto tangent = float3(
            1.f + sign * normal.x() * normal.x() * a, sign * b, -sign * normal.x());
        auto bitangent = float3(b, sign + normal.y() * normal.y() * a, -normal.y());
        auto bounce = tangent * (radius * cos(angle))
                      + bitangent * (radius * sin(angle)) + normal * lift;

        auto reach = select(hit.w() >= 0.f, constant(occlusionRadius), -1.f);
        write(rays, i * 2u, float4(point, 0.f));
        write(rays, i * 2u + 1u, float4(bounce, reach));
    }

    Uniform<InputBuffer> primary;
    Uniform<InputBuffer> hits;
    Uniform<OutputBuffer> rays;
    Uniform<UInt> frame;

    EACP_SHADER(primary, hits, rays, frame)
};

// Each pixel's visible fraction, as the signal the denoiser takes: open sky
// and pixels without a hit read 1.
struct OcclusionSignalKernel final : ComputeProgram
{
    OcclusionSignalKernel() { compile(); }

    void define() override
    {
        auto pixel = threadId();
        auto sum = constant(0.f);

        for (unsigned sample = 0; sample < samplesPerPixel; ++sample)
            sum =
                sum + visibility[pixel * unsignedInteger(samplesPerPixel) + sample];

        auto open = sum / static_cast<float>(samplesPerPixel);
        auto value = select(hits.read4(pixel * 2u).w() >= 0.f, open, 1.f);
        write(signal, pixel, float4(value, value, value, 1.f));
    }

    Uniform<InputBuffer> visibility;
    Uniform<InputBuffer> hits;
    Uniform<OutputBuffer> signal;

    EACP_SHADER(visibility, hits, signal)
};

// The hits shaded by one light, grey with a sky behind: the picture the
// occlusion is composited onto.
struct LambertKernel final : ComputeProgram
{
    LambertKernel() { compile(); }

    void define() override
    {
        auto p = threadId2();
        auto index = p.y() * gridWidth() + p.x();
        auto hit = hits.read4(index * 2u);
        auto direction = primary.read4(index * 2u + 1u).xyz();
        auto normal = facingNormal(hit.xyz(), direction);
        auto light = normalize(float3(constant(0.4f), 1.f, 0.3f));
        auto diffuse = max(dot(normal, light), 0.f) * 0.55f + 0.45f;
        auto surface = float3(constant(0.85f), 0.8f, 0.75f) * diffuse;
        auto sky = float3(constant(0.55f), 0.7f, 0.9f);
        write(image, p, float4(select(hit.w() >= 0.f, surface, sky), 1.f));
    }

    Uniform<InputBuffer> primary;
    Uniform<InputBuffer> hits;
    Uniform<StorageTexture2D<TextureFormat::RGBA16Float>> image;

    EACP_SHADER(primary, hits, image)
};

TraceScene occlusionScene()
{
    auto scene = TraceScene {};
    scene.meshes.add(groundMesh(30.f));
    scene.meshes.add(boxMesh());
    scene.meshes.add(sphereMesh(24, 36));

    auto place = [&](int mesh, const Mat4& transform)
    {
        auto instance = TraceInstance {};
        instance.mesh = mesh;
        instance.transform = transform;
        instance.id = static_cast<std::uint32_t>(scene.instances.size());
        scene.instances.add(instance);
    };

    place(0, Mat4 {});
    place(1, placement({0.f, 0.5f, 0.f}, 0.5f, 0.f, {1.f, 1.f, 1.f}));
    place(1, placement({1.5f, 0.8f, -0.8f}, 0.2f, 0.f, {0.6f, 1.6f, 0.6f}));
    place(2, placement({-1.4f, 0.5f, 0.5f}, 0.f, 0.f, {0.5f, 0.5f, 0.5f}));
    place(1, placement({-0.2f, 1.25f, -1.6f}, 0.f, 0.f, {3.f, 0.1f, 1.f}));
    return scene;
}

TraceCamera occlusionCamera()
{
    return TraceCamera::lookAt({3.4f, 2.8f, 4.4f},
                               {0.f, 0.4f, 0.f},
                               {0.f, 1.f, 0.f},
                               0.75f,
                               static_cast<float>(imageWidth)
                                   / static_cast<float>(imageHeight));
}

Texture storageTexture(int width, int height)
{
    auto descriptor = TextureDescriptor {};
    descriptor.width = width;
    descriptor.height = height;
    descriptor.format = TextureFormat::RGBA16Float;
    descriptor.computeWrite = true;
    return Device::shared().makeTexture(descriptor);
}

Buffer storageBuffer(std::int64_t bytes)
{
    return Device::shared().makeBuffer(bytes, BufferUsage::Storage);
}

enum class Encoding
{
    Linear,
    Gamma
};

float encoded(float linear, Encoding encoding)
{
    auto clamped = std::clamp(linear, 0.f, 1.f);
    return encoding == Encoding::Gamma ? std::pow(clamped, 1.f / 2.2f) : clamped;
}

eacp::Graphics::Image imageOf(const Texture& texture, Encoding encoding)
{
    auto halves = Vector<std::uint16_t>(texture.width() * texture.height() * 4);
    texture.read(halves.data());

    auto image = eacp::Graphics::Image(texture.width(), texture.height());

    for (int y = 0; y < texture.height(); ++y)
        for (int x = 0; x < texture.width(); ++x)
        {
            auto at = (y * texture.width() + x) * 4;
            auto channel = [&](int c)
            { return encoded(halfToFloat(halves[at + c]), encoding); };
            image.set(x, y, {channel(0), channel(1), channel(2), 1.f});
        }

    return image;
}

struct Rendered
{
    eacp::Graphics::Image composite;
    eacp::Graphics::Image occlusion;
};

Rendered renderOcclusion()
{
    auto pixels = imageWidth * imageHeight;
    auto rayCount = pixels * samplesPerPixel;

    auto tracer = makeTracer();
    tracer->setScene(occlusionScene());

    auto primary =
        storageBuffer(static_cast<std::int64_t>(sizeof(TraceRay)) * pixels);
    auto hits = storageBuffer(traceResultBytes(TraceQuery::ClosestHit, pixels));
    auto bounces =
        storageBuffer(static_cast<std::int64_t>(sizeof(TraceRay)) * rayCount);
    auto visibility = storageBuffer(traceResultBytes(TraceQuery::AnyHit, rayCount));
    auto signal = storageBuffer(static_cast<std::int64_t>(sizeof(Vec4)) * pixels);
    auto scene = storageTexture(imageWidth, imageHeight);
    auto composite = storageTexture(imageWidth, imageHeight);

    auto cameraRays = CameraRayKernel {};
    auto occlusionRays = OcclusionRayKernel {};
    auto occlusionSignal = OcclusionSignalKernel {};
    auto lambert = LambertKernel {};
    auto compose = TraceCompositeKernel {};

    for (auto* kernel: Array<ComputeProgram*, 5> {
             &cameraRays, &occlusionRays, &occlusionSignal, &lambert, &compose})
        kernel->prepare();

    auto denoiser = TraceDenoiser {};
    denoiser.resize(imageWidth, imageHeight);

    for (int frame = 0; frame < frames; ++frame)
    {
        auto commands = Device::shared().makeCommandBuffer();

        {
            auto pass = commands.beginCompute();
            cameraRays.rays = primary;
            cameraRays.setCamera(occlusionCamera());
            pass.dispatch(cameraRays, imageWidth, imageHeight);

            tracer->trace(pass, TraceQuery::ClosestHit, {&primary, pixels}, hits);

            occlusionRays.primary = primary;
            occlusionRays.hits = hits;
            occlusionRays.rays = bounces;
            occlusionRays.frame = static_cast<std::uint32_t>(frame);
            pass.dispatch(occlusionRays, rayCount);

            tracer->trace(
                pass, TraceQuery::AnyHit, {&bounces, rayCount}, visibility);

            occlusionSignal.visibility = visibility;
            occlusionSignal.hits = hits;
            occlusionSignal.signal = signal;
            pass.dispatch(occlusionSignal, pixels);

            denoiser.denoise(pass, signal, hits, 2);

            lambert.primary = primary;
            lambert.hits = hits;
            lambert.image = scene;
            pass.dispatch(lambert, imageWidth, imageHeight);

            compose.traced.set(*denoiser.result(), 1.f, 0.f);
            compose.scene = scene;
            compose.target = composite;
            pass.dispatch(compose, imageWidth, imageHeight);
        }

        commands.commit();
    }

    return {imageOf(composite, Encoding::Gamma),
            imageOf(*denoiser.result(), Encoding::Linear)};
}

// Where a world point lands in the picture.
eacp::Graphics::Color colourAt(const eacp::Graphics::Image& image, const Vec3& point)
{
    auto camera = occlusionCamera();
    auto toPoint = point - camera.eye;
    auto depth = eacp::Maths::dot(toPoint, camera.forward);
    auto u = eacp::Maths::dot(toPoint, camera.right)
             / (depth * eacp::Maths::dot(camera.right, camera.right));
    auto v = eacp::Maths::dot(toPoint, camera.up)
             / (depth * eacp::Maths::dot(camera.up, camera.up));
    auto x = static_cast<int>((u + 1.f) * 0.5f * static_cast<float>(imageWidth));
    auto y = static_cast<int>((1.f - v) * 0.5f * static_cast<float>(imageHeight));
    return image.at(std::clamp(x, 0, imageWidth - 1),
                    std::clamp(y, 0, imageHeight - 1));
}
} // namespace
} // namespace TraceRenderTests

using namespace TraceRenderTests;

auto tOcclusion = test("TraceRender/ambientOcclusionOfASimpleScene") = []
{
    if (!Device::shared().isValid())
        return;

    auto rendered = renderOcclusion();
    check(rendered.composite.isValid() && rendered.occlusion.isValid());

    if (!rendered.composite.isValid())
        return;

    GoldenImages::saveRender(rendered.occlusion, "TraceAmbientOcclusionSignal");

    auto open = colourAt(rendered.occlusion, {2.5f, 0.f, 2.5f});
    auto crease = colourAt(rendered.occlusion, {0.45f, 0.02f, 0.75f});
    auto underShelf = colourAt(rendered.occlusion, {-0.2f, 0.02f, -1.6f});
    auto sky = rendered.composite.at(imageWidth / 2, 2);

    auto measured = eacp::Strings::format(
        "open {}, crease {}, under the shelf {}", open.r, crease.r, underShelf.r);
    check(open.r > 0.9f, "open ground sees the whole sky: " + measured);
    check(crease.r < open.r - 0.15f,
          "the ground by the cube is occluded: " + measured);
    check(underShelf.r < crease.r, "and under the shelf more so: " + measured);
    check(sky.b > sky.r, "the sky passes through the composite");

    auto family = GoldenImages::backendFamily();
    auto golden = GoldenImages::loadGolden(family, "TraceAmbientOcclusion");

    if (!golden.isValid() && !GoldenImages::updatingGoldens())
    {
        GoldenImages::saveRender(rendered.composite, "TraceAmbientOcclusion");
        eacp::Console::print(eacp::Strings::format(
            "TraceAmbientOcclusion: no {} golden yet, compared nothing", family));
        return;
    }

    auto tolerance = GoldenImages::Tolerance {};
    tolerance.meanError = 2.f;
    check(GoldenImages::matchesGolden(
        rendered.composite, "TraceAmbientOcclusion", tolerance));
};
