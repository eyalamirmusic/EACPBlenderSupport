#pragma once

#include <BlenderSupportBlocks/Instances/InstanceTransform.h>
#include <BlenderSupportBlocks/Shading/SceneUniforms.h>
#include <BlenderSupportBlocks/Shadows/ShadowReceiver.h>

// The one shader the demo writes itself, as a game would: its own instance
// struct, the blocks' uniform groups as members, and define() calling the
// blocks' shading functions. It depends on nothing the shader tool cannot
// build, so the app precompiles it (SceneShaderSet.cpp).
namespace BlocksSceneDemo
{
namespace Blocks = BlenderSupport::Blocks;
namespace GPU = eacp::GPU;

using eacp::Maths::Vec4;

// The game's per-instance struct: what its shader reads beside the transform.
struct SceneInstance final
{
    // Linear rgb, and how much of the haze the instance takes in w.
    Vec4 colour;
    // x wrap, y gloss, z emission.
    Vec4 look;
};

struct SceneSurfaceProgram final : Blocks::ComposedProgram
{
    SceneSurfaceProgram() { compile(); }

    void reflectMembers(GPU::ShaderVisitor& visitor) override
    {
        camera.visit(visitor);
        light.visit(visitor);
        shadow.visit(visitor);
        haze.visit(visitor);
    }

    void define() override;

    Blocks::CameraUniforms camera;
    Blocks::StylisedLightUniforms light;
    Blocks::ShadowReceiverUniforms shadow;
    Blocks::HazeUniforms haze;
};
} // namespace BlocksSceneDemo
