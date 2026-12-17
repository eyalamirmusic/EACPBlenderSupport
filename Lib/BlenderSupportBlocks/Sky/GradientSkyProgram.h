#pragma once

#include "../Shading/SceneUniforms.h"
#include "../Shading/ToneCurve.h"

namespace BlenderSupport::Blocks
{
struct SkyCornerVertex final
{
    Vec2 position;
};

// A gradient sky with a sun glow behind everything: one triangle covering
// the screen at the far plane, so prepare it with depth testing LessEqual
// and no depth writes, and draw it first or last. Its colour goes through
// the blocksToneCurve override like the game's own shaders.
struct GradientSkyProgram final : ComposedProgram
{
    GradientSkyProgram() { compile(); }

    void reflectMembers(GPU::ShaderVisitor& visitor) override
    {
        gradient.visit(visitor);
        EACP_GPU_FIELDS(visitor,
                        cameraForward,
                        cameraRight,
                        cameraUp,
                        lensScale,
                        towardSun,
                        sunColour)
    }

    // The camera's unit basis, its vertical field of view in radians and the
    // view's width over height.
    void setView(const Vec3& forward,
                 const Vec3& right,
                 const Vec3& up,
                 float verticalFieldOfView,
                 float aspect);

    // Uploads the triangle on first use, then draws it.
    void draw(GPU::RenderPass& pass);

    void define() override;

    SkyGradientUniforms gradient;
    GPU::Uniform<GPU::Float3> cameraForward;
    GPU::Uniform<GPU::Float3> cameraRight;
    GPU::Uniform<GPU::Float3> cameraUp;
    GPU::Uniform<GPU::Float2> lensScale;
    GPU::Uniform<GPU::Float3> towardSun;
    // Linear; black for no sun.
    GPU::Uniform<GPU::Float3> sunColour;
};
} // namespace BlenderSupport::Blocks
