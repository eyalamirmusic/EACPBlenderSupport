#include "TraceDenoiser.h"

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

bool valid(const std::optional<Buffer>& buffer)
{
    return buffer.has_value() && buffer->isValid();
}
} // namespace

void TemporalAccumulationKernel::define()
{
    auto p = threadPosition();
    auto index = p.y * gridWidth() + p.x;
    auto current = signal.read4(index);
    auto surface = guide.read4(index * guideStride);
    auto previous = historyGuide.read4(index);
    auto past = history.read4(index);

    auto sameSurface =
        surface.w() >= 0.f && previous.w() >= 0.f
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
    history = zeroedRecords(pixels);
    historyGuide = zeroedRecords(pixels);
    scratch[0] = zeroedRecords(pixels);
    scratch[1] = zeroedRecords(pixels);

    auto descriptor = TextureDescriptor {};
    descriptor.width = width;
    descriptor.height = height;
    descriptor.format = TextureFormat::RGBA16Float;
    descriptor.computeWrite = true;
    texture = Device::shared().makeTexture(descriptor);

    return valid(history) && valid(historyGuide) && valid(scratch[0])
           && valid(scratch[1]) && texture->isValid();
}

void TraceDenoiser::reset()
{
    if (!valid(history))
        return;

    auto zeroes = Vector<Vec4>(currentWidth * currentHeight);
    auto bytes = static_cast<std::int64_t>(zeroes.size() * sizeof(Vec4));
    history->update(zeroes.data(), bytes);
    historyGuide->update(zeroes.data(), bytes);
}

void TraceDenoiser::denoise(ComputePass& pass,
                            const Buffer& signal,
                            const Buffer& guide,
                            int guideStride,
                            const TraceDenoiserSettings& settings)
{
    if (!valid(history) || !prepareKernels())
        return;

    auto stride = static_cast<std::uint32_t>(guideStride);
    const auto* current = &signal;

    if (settings.temporal)
    {
        temporal->signal = signal;
        temporal->guide = guide;
        temporal->history = *history;
        temporal->historyGuide = *historyGuide;
        temporal->guideStride = stride;
        temporal->limits = Vec4 {
            settings.maxHistory, settings.historyNormal, settings.historyDepth, 0.f};
        pass.dispatch(*temporal, currentWidth, currentHeight);
        current = &*history;
    }

    for (int i = 0; i < settings.iterations; ++i)
    {
        auto& target = *scratch[i % 2];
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
