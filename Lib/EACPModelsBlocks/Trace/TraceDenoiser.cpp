#include "TraceDenoiser.h"

#include <algorithm>
#include <cstdlib>

namespace EACPModels::Blocks
{
namespace
{
using namespace eacp::GPU;

constexpr float splineTaps[] = {3.f / 8.f, 1.f / 4.f, 1.f / 16.f};

Float luminanceOf(const Float3& colour)
{
    return colour.x() * 0.2126f + colour.y() * 0.7152f + colour.z() * 0.0722f;
}

Buffer zeroedRecords(int count)
{
    auto records = Vector<Vec4>(count);
    return Device::shared().makeBuffer(records, BufferUsage::Storage);
}

bool allValid(const Vector<Buffer>& buffers)
{
    return buffers.size() == 2
           && std::all_of(buffers.begin(),
                          buffers.end(),
                          [](const Buffer& buffer) { return buffer.isValid(); });
}
} // namespace

TemporalAccumulationKernel::TemporalAccumulationKernel()
{
    motion.sampling =
        TextureSampling {TextureFilter::Nearest, TextureAddressMode::Clamp};
    compile();
}

void TemporalAccumulationKernel::define()
{
    auto p = threadPosition();
    auto width = gridWidth();
    auto height = gridHeight();
    auto index = p.y * width + p.x;
    auto current = signal.read4(index);
    auto surface = guide.read4(index * guideStride);

    auto size = float2(toFloat(width), toFloat(height));
    auto uv = (float2(toFloat(p.x), toFloat(p.y)) + 0.5f) / size;
    auto moved = sampleLevel(motion, uv, 0.f).xy() * limits.w();
    auto previousUv = uv - moved;
    auto onScreen = previousUv.x() >= 0.f && previousUv.x() < 1.f
                    && previousUv.y() >= 0.f && previousUv.y() < 1.f;
    auto previousPixel = min(max(floor(previousUv * size), 0.f), size - 1.f);
    auto previousIndex =
        toUInt(previousPixel.y()) * width + toUInt(previousPixel.x());
    auto previous = previousGuide.read4(previousIndex);
    auto past = previousHistory.read4(previousIndex);

    auto sameSurface =
        onScreen && surface.w() >= 0.f && previous.w() >= 0.f
        && dot(surface.xyz(), previous.xyz()) > limits.y()
        && abs(surface.w() - previous.w()) <= limits.z() * surface.w();
    auto count = select(sameSurface, min(past.w() + 1.f, limits.x()), 1.f);
    auto mean = past.xyz() + (current.xyz() - past.xyz()) / count;

    write(history, index, float4(mean, count));
    write(historyGuide, index, surface);
}

void AtrousKernel::define()
{
    auto p = threadPosition();
    auto width = gridWidth();
    auto height = gridHeight();
    auto index = p.y * width + p.x;
    auto centre = source.read4(index);
    auto surface = guide.read4(index * guideStride);
    auto centreLuminance = luminanceOf(centre.xyz());
    auto luminanceSigma = stops.z() / sqrt(max(centre.w(), 1.f)) + 1e-4f;
    auto lastX = toInt(width) - 1;
    auto lastY = toInt(height) - 1;

    auto sum = float4(constant(0.f), 0.f, 0.f, 0.f);
    auto weights = constant(0.f);

    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
        {
            auto tap = splineTaps[std::abs(dx)] * splineTaps[std::abs(dy)];
            auto distance = static_cast<float>(std::abs(dx) + std::abs(dy));
            auto x = max(min(toInt(p.x) + step * dx, lastX), 0);
            auto y = max(min(toInt(p.y) + step * dy, lastY), 0);
            auto neighbourIndex = toUInt(y) * width + toUInt(x);
            auto neighbour = source.read4(neighbourIndex);
            auto neighbourSurface = guide.read4(neighbourIndex * guideStride);

            auto normalWeight = pow(
                max(dot(surface.xyz(), neighbourSurface.xyz()), 1e-4f), stops.x());
            auto depthScale =
                stops.y() * abs(surface.w()) * toFloat(step) * distance + 1e-4f;
            auto depthWeight =
                exp(-abs(surface.w() - neighbourSurface.w()) / depthScale);
            auto luminanceWeight =
                exp(-abs(luminanceOf(neighbour.xyz()) - centreLuminance)
                    / luminanceSigma);
            auto weight = select(neighbourSurface.w() >= 0.f,
                                 normalWeight * depthWeight * luminanceWeight * tap,
                                 0.f);

            sum = sum + neighbour * weight;
            weights = weights + weight;
        }

    auto filtered = sum.xyz() / max(weights, 1e-6f);
    auto kept = select(surface.w() >= 0.f, filtered, centre.xyz());
    write(target, index, float4(kept, centre.w()));
}

void SignalToTextureKernel::define()
{
    auto p = threadId2();
    auto index = p.y() * gridWidth() + p.x();
    write(target, p, source.read4(index));
}

TraceDenoiser::TraceDenoiser() = default;
TraceDenoiser::~TraceDenoiser() = default;
TraceDenoiser::TraceDenoiser(TraceDenoiser&&) noexcept = default;
TraceDenoiser& TraceDenoiser::operator=(TraceDenoiser&&) noexcept = default;

bool TraceDenoiser::prepareKernels()
{
    if (!temporal)
    {
        temporal = makeOwned<TemporalAccumulationKernel>();
        temporal->prepare();
        atrous = makeOwned<AtrousKernel>();
        atrous->prepare();
        toTexture = makeOwned<SignalToTextureKernel>();
        toTexture->prepare();
    }

    return temporal->isValid() && atrous->isValid() && toTexture->isValid();
}

bool TraceDenoiser::resize(int width, int height)
{
    if (!Device::shared().isValid() || width <= 0 || height <= 0
        || !prepareKernels())
        return false;

    if (width == currentWidth && height == currentHeight && texture.has_value())
        return true;

    currentWidth = width;
    currentHeight = height;
    lastResult = nullptr;

    auto pixels = width * height;

    histories.clear();
    historyGuides.clear();
    scratch.clear();

    for (int i = 0; i < 2; ++i)
    {
        histories.add(zeroedRecords(pixels));
        historyGuides.add(zeroedRecords(pixels));
        scratch.add(zeroedRecords(pixels));
    }

    latestHistory = 0;

    auto descriptor = TextureDescriptor {};
    descriptor.width = width;
    descriptor.height = height;
    descriptor.format = TextureFormat::RGBA16Float;
    descriptor.computeWrite = true;
    texture = Device::shared().makeTexture(descriptor);

    if (!stillMotion.has_value())
    {
        auto still = TextureDescriptor {};
        still.width = 1;
        still.height = 1;
        still.format = TextureFormat::RGBA16Float;
        auto zero = Array<std::uint16_t, 4> {};
        stillMotion = Device::shared().makeTexture(still, zero.data());
    }

    return allValid(histories) && allValid(historyGuides) && allValid(scratch)
           && texture->isValid() && stillMotion->isValid();
}

void TraceDenoiser::reset()
{
    if (!allValid(histories) || !allValid(historyGuides))
        return;

    auto zeroes = Vector<Vec4>(currentWidth * currentHeight);
    auto bytes = static_cast<std::int64_t>(zeroes.size() * sizeof(Vec4));

    for (int i = 0; i < 2; ++i)
    {
        histories[i].update(zeroes.data(), bytes);
        historyGuides[i].update(zeroes.data(), bytes);
    }
}

void TraceDenoiser::denoise(ComputePass& pass,
                            const Buffer& signal,
                            const Buffer& guide,
                            int guideStride,
                            const TraceDenoiserSettings& settings,
                            const Texture* motion)
{
    if (!allValid(histories) || !allValid(scratch) || !prepareKernels())
        return;

    auto stride = static_cast<std::uint32_t>(guideStride);
    const auto* current = &signal;

    if (settings.temporal)
    {
        auto previous = latestHistory;
        auto next = 1 - previous;
        auto reprojects = motion != nullptr && motion->isValid();
        temporal->signal = signal;
        temporal->guide = guide;
        temporal->previousHistory = histories[previous];
        temporal->previousGuide = historyGuides[previous];
        temporal->history = histories[next];
        temporal->historyGuide = historyGuides[next];
        temporal->motion = reprojects ? *motion : *stillMotion;
        temporal->guideStride = stride;
        temporal->limits = Vec4 {settings.maxHistory,
                                 settings.historyNormal,
                                 settings.historyDepth,
                                 reprojects ? 1.f : 0.f};
        pass.dispatch(*temporal, currentWidth, currentHeight);
        current = &histories[next];
        latestHistory = next;
    }

    for (int i = 0; i < settings.iterations; ++i)
    {
        auto& target = scratch[i % 2];
        atrous->source = *current;
        atrous->guide = guide;
        atrous->target = target;
        atrous->guideStride = stride;
        atrous->step = 1 << i;
        atrous->stops = Vec4 {
            settings.normalPower, settings.depthSigma, settings.luminanceSigma, 0.f};
        pass.dispatch(*atrous, currentWidth, currentHeight);
        current = &target;
    }

    lastResult = current;
    toTexture->source = *current;
    toTexture->target = *texture;
    pass.dispatch(*toTexture, currentWidth, currentHeight);
}

const Texture* TraceDenoiser::result() const
{
    return texture.has_value() && texture->isValid() ? &*texture : nullptr;
}

const Buffer* TraceDenoiser::resultBuffer() const
{
    return lastResult;
}
} // namespace EACPModels::Blocks
