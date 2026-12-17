#pragma once

#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
// The texel at a record of a SceneColourPyramid, stored as four halves in the
// two words of one 8-byte record (InputBuffer::readHalf4's layout).
inline eacp::GPU::Float4 pyramidTexel(const eacp::GPU::OutputBuffer& pyramid,
                                      const eacp::GPU::UInt& record)
{
    using namespace eacp::GPU;
    auto words = pyramid.read2(record);
    return float4(unpackHalf2(asUInt(words.x())), unpackHalf2(asUInt(words.y())));
}

// Level 0 of the pyramid: the opaque scene's HDR target averaged over blocks
// of factor x factor texels (factor 1, 2 or 4), one thread per level texel.
struct SceneColourBaseKernel final : eacp::GPU::ComputeProgram
{
    static constexpr int maxFactor = 4;

    eacp::GPU::Uniform<eacp::GPU::Texture2D> source;
    eacp::GPU::Uniform<eacp::GPU::OutputBuffer> pyramid;
    eacp::GPU::Uniform<eacp::GPU::UInt> sourceWidth;
    eacp::GPU::Uniform<eacp::GPU::UInt> sourceHeight;
    eacp::GPU::Uniform<eacp::GPU::UInt> factor;
    eacp::GPU::Uniform<eacp::GPU::UInt> levelWidth;
    eacp::GPU::Uniform<eacp::GPU::UInt> firstRecord;

    EACP_SHADER(
        source, pyramid, sourceWidth, sourceHeight, factor, levelWidth, firstRecord)

    SceneColourBaseKernel() { compile(); }

    void define() override
    {
        using namespace eacp::GPU;

        auto p = threadPosition();
        auto sum = float4(constant(0.f), 0.f, 0.f, 0.f);
        auto lastX = sourceWidth - 1u;
        auto lastY = sourceHeight - 1u;

        for (unsigned dy = 0; dy < maxFactor; ++dy)
            for (unsigned dx = 0; dx < maxFactor; ++dx)
            {
                auto x = min(p.x * factor + dx, lastX);
                auto y = min(p.y * factor + dy, lastY);
                auto inBlock = factor > dx && factor > dy;
                auto texel = fetch(source, int2(toInt(x), toInt(y)));
                sum = sum
                      + select(inBlock, texel, float4(constant(0.f), 0.f, 0.f, 0.f));
            }

        auto count = toFloat(factor * factor);
        writeHalf4(pyramid, firstRecord + p.y * levelWidth + p.x, sum / count);
    }
};

// One level of the pyramid from the level above it: each texel the mean of
// the 2x2 block under it, clamped at the odd edge.
struct SceneColourReduceKernel final : eacp::GPU::ComputeProgram
{
    eacp::GPU::Uniform<eacp::GPU::OutputBuffer> pyramid;
    eacp::GPU::Uniform<eacp::GPU::UInt> sourceRecord;
    eacp::GPU::Uniform<eacp::GPU::UInt> sourceWidth;
    eacp::GPU::Uniform<eacp::GPU::UInt> sourceHeight;
    eacp::GPU::Uniform<eacp::GPU::UInt> targetRecord;
    eacp::GPU::Uniform<eacp::GPU::UInt> targetWidth;

    EACP_SHADER(
        pyramid, sourceRecord, sourceWidth, sourceHeight, targetRecord, targetWidth)

    SceneColourReduceKernel() { compile(); }

    void define() override
    {
        using namespace eacp::GPU;

        auto p = threadPosition();
        auto lastX = sourceWidth - 1u;
        auto lastY = sourceHeight - 1u;
        auto sum = float4(constant(0.f), 0.f, 0.f, 0.f);

        for (unsigned dy = 0; dy < 2; ++dy)
            for (unsigned dx = 0; dx < 2; ++dx)
            {
                auto x = min(p.x * 2u + dx, lastX);
                auto y = min(p.y * 2u + dy, lastY);
                sum =
                    sum + pyramidTexel(pyramid, sourceRecord + y * sourceWidth + x);
            }

        writeHalf4(pyramid, targetRecord + p.y * targetWidth + p.x, sum * 0.25f);
    }
};
} // namespace BlenderSupport::Render
