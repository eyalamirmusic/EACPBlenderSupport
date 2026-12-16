#pragma once

#include "FullscreenTriangle.h"

#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
struct TonemapShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::Texture2D> hdrImage;
    eacp::GPU::Uniform<eacp::GPU::Float> exposure;
    eacp::GPU::Uniform<eacp::GPU::Float> operatorIndex;

    EACP_SHADER(hdrImage, exposure, operatorIndex)

    TonemapShader()
    {
        compile();
        setVertices(fullscreenTriangle);
    }

    void define() override
    {
        using namespace eacp::GPU;

        auto position = vertexInput(&FullscreenVertex::position);
        setPosition(float4(position, 0.f, 1.f));

        auto texel = toInt(fragmentCoordinate().xy());
        auto hdr = load(hdrImage, texel, 0).xyz();
        auto exposed = max(hdr * exposure, 0.f);

        auto neutral = khronosPbrNeutral(exposed);
        auto aces = acesHill(exposed);
        auto clamped = saturate3(exposed);

        auto mapped = select(operatorIndex < 0.5f,
                             neutral,
                             select(operatorIndex < 1.5f, aces, clamped));

        auto encoded = float3(linearToSrgb(mapped.x()),
                              linearToSrgb(mapped.y()),
                              linearToSrgb(mapped.z()));

        setFragment(float4(encoded, 1.f));
    }

private:
    eacp::GPU::Float3 saturate3(const eacp::GPU::Float3& value)
    {
        return eacp::GPU::min(eacp::GPU::max(value, 0.f), 1.f);
    }

    eacp::GPU::Float linearToSrgb(const eacp::GPU::Float& value)
    {
        using namespace eacp::GPU;

        auto linear = min(max(value, 0.f), 1.f);
        auto curve = 1.055f * pow(linear, 1.f / 2.4f) - 0.055f;
        return select(linear <= 0.0031308f, linear * 12.92f, curve);
    }

    eacp::GPU::Float3 khronosPbrNeutral(const eacp::GPU::Float3& colour)
    {
        using namespace eacp::GPU;

        constexpr auto startCompression = 0.8f - 0.04f;
        constexpr auto desaturation = 0.15f;
        constexpr auto d = 1.f - startCompression;

        auto x = min(colour.x(), min(colour.y(), colour.z()));
        auto offset = select(x < 0.08f, x - 6.25f * x * x, 0.04f);
        auto shifted = colour - float3(offset, offset, offset);

        auto peak = max(shifted.x(), max(shifted.y(), shifted.z()));
        auto safePeak = max(peak, 1e-6f);
        auto newPeak = 1.f - d * d / (safePeak + d - startCompression);
        auto compressed = shifted * (newPeak / safePeak);
        auto g = 1.f - 1.f / (desaturation * (safePeak - newPeak) + 1.f);
        auto desaturated = mix(compressed, float3(newPeak, newPeak, newPeak), g);

        return saturate3(select(peak < startCompression, shifted, desaturated));
    }

    eacp::GPU::Float3 acesHill(const eacp::GPU::Float3& colour)
    {
        using namespace eacp::GPU;

        auto input =
            float3(dot(float3(constant(0.59719f), 0.35458f, 0.04823f), colour),
                   dot(float3(constant(0.07600f), 0.90834f, 0.01566f), colour),
                   dot(float3(constant(0.02840f), 0.13383f, 0.83777f), colour));

        auto a = input * (input + 0.0245786f) - 0.000090537f;
        auto b = input * (input * 0.983729f + 0.4329510f) + 0.238081f;
        auto fitted = a / b;

        auto output =
            float3(dot(float3(constant(1.60475f), -0.53108f, -0.07367f), fitted),
                   dot(float3(constant(-0.10208f), 1.10813f, -0.00605f), fitted),
                   dot(float3(constant(-0.00327f), -0.07276f, 1.07602f), fitted));

        return saturate3(output);
    }
};
} // namespace BlenderSupport::Render
