#pragma once

#include <BlenderSupport/Common.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
// A vertex already in clip space (z = 0, w = 1) with its display colour.
struct OverlayVertex
{
    Vec2 position;
    Vec4 colour;
};

// Flat-coloured 2D geometry drawn over a finished picture, faded by opacity.
struct OverlayShader final : eacp::GPU::ShaderProgram
{
    eacp::GPU::Uniform<eacp::GPU::Float> opacity;

    EACP_SHADER(opacity)

    OverlayShader() { compile(); }

    void define() override
    {
        using namespace eacp::GPU;

        auto position = vertexInput(&OverlayVertex::position);
        auto colour = varying(vertexInput(&OverlayVertex::colour));
        setPosition(float4(position, 0.f, 1.f));
        setFragment(float4(colour.xyz(), colour.w() * opacity));
    }
};
} // namespace BlenderSupport::Render
