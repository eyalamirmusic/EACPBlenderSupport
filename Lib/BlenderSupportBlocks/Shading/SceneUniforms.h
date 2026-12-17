#pragma once

#include "Shading.h"

// Uniform groups a game puts in its programs as members, visits from
// reflectMembers, and sets once per pass. Each visits its members under
// names of its own (blocks...), so any mix of groups and a game's own
// uniforms lands in one uniform block without a clash, and the whole block is
// still one upload per program bind - nothing per draw.
//
//   struct GroundProgram final : Blocks::ComposedProgram
//   {
//       Blocks::CameraUniforms camera;
//       Blocks::StylisedLightUniforms light;
//       GPU::Uniform<GPU::Float3> tint;
//
//       void reflectMembers(GPU::ShaderVisitor& visitor) override
//       {
//           camera.visit(visitor);
//           light.visit(visitor);
//           EACP_GPU_FIELDS(visitor, tint)
//       }
//   };
namespace BlenderSupport::Blocks
{
struct CameraUniforms final
{
    void visit(GPU::ShaderVisitor& visitor)
    {
        visitor("blocksViewProjection", viewProjection);
        visitor("blocksEyePosition", eyePosition);
    }

    void set(const Mat4& viewProjectionToUse, const Vec3& eye)
    {
        viewProjection = viewProjectionToUse;
        eyePosition = eye;
    }

    GPU::Uniform<GPU::Float4x4> viewProjection;
    GPU::Uniform<GPU::Float3> eyePosition;
};

// Linear colours; directions point toward the light and need not be unit.
// The defaults are a plain white key over a grey sky and ground.
struct StylisedLight final
{
    Vec3 towardKey = normalize(Vec3 {0.6f, 1.f, 0.4f});
    Vec3 keyColour {1.f, 1.f, 1.f};
    Vec3 skyAmbient {0.3f, 0.3f, 0.3f};
    Vec3 groundAmbient {0.12f, 0.12f, 0.12f};
    Vec3 rimDirection = normalize(Vec3 {-0.4f, 0.3f, -0.8f});
    Vec3 rimColour {1.f, 1.f, 1.f};
    float specularStrength = 0.55f;
    float rimStrength = 0.55f;
};

struct StylisedLightUniforms final
{
    void visit(GPU::ShaderVisitor& visitor)
    {
        visitor("blocksTowardKey", towardKey);
        visitor("blocksKeyColour", keyColour);
        visitor("blocksSkyAmbient", skyAmbient);
        visitor("blocksGroundAmbient", groundAmbient);
        visitor("blocksRimDirection", rimDirection);
        visitor("blocksRimColour", rimColour);
        visitor("blocksLightStrengths", strengths);
    }

    void set(const StylisedLight& light)
    {
        towardKey = light.towardKey;
        keyColour = light.keyColour;
        skyAmbient = light.skyAmbient;
        groundAmbient = light.groundAmbient;
        rimDirection = light.rimDirection;
        rimColour = light.rimColour;
        strengths = Vec2 {light.specularStrength, light.rimStrength};
    }

    Shading::StylisedLightValues values() const
    {
        return {towardKey,
                keyColour,
                skyAmbient,
                groundAmbient,
                rimDirection,
                rimColour,
                strengths.x(),
                strengths.y()};
    }

    GPU::Uniform<GPU::Float3> towardKey;
    GPU::Uniform<GPU::Float3> keyColour;
    GPU::Uniform<GPU::Float3> skyAmbient;
    GPU::Uniform<GPU::Float3> groundAmbient;
    GPU::Uniform<GPU::Float3> rimDirection;
    GPU::Uniform<GPU::Float3> rimColour;
    GPU::Uniform<GPU::Float2> strengths;
};

// Exponential distance fog thinned with height (Shading::hazeAmount).
struct Haze final
{
    Vec3 colour {0.7f, 0.75f, 0.8f};
    float start = 12.f;
    float density = 0.055f;
    float heightFalloff = 0.09f;
};

struct HazeUniforms final
{
    void visit(GPU::ShaderVisitor& visitor)
    {
        visitor("blocksHazeColour", colour);
        visitor("blocksHazeParameters", parameters);
    }

    void set(const Haze& haze)
    {
        colour = haze.colour;
        parameters = Vec3 {haze.start, haze.density, haze.heightFalloff};
    }

    GPU::Float amountAt(const GPU::Float3& eye, const GPU::Float3& world) const
    {
        return Shading::hazeAmount(
            eye, world, parameters.x(), parameters.y(), parameters.z());
    }

    // `strength` scales the haze per surface: 0 for what stands beyond it,
    // such as a sky's own sun and clouds.
    GPU::Float3 applyTo(const GPU::Float3& shaded,
                        const GPU::Float3& eye,
                        const GPU::Float3& world,
                        const GPU::Float& strength) const
    {
        return eacp::GPU::mix(shaded, colour, amountAt(eye, world) * strength);
    }

    GPU::Uniform<GPU::Float3> colour;
    GPU::Uniform<GPU::Float3> parameters;
};

struct SkyGradient final
{
    Vec3 horizonColour {0.5f, 0.78f, 1.f};
    Vec3 skyColour {0.25f, 0.68f, 1.f};
    Vec3 zenithColour {0.12f, 0.4f, 0.86f};
};

struct SkyGradientUniforms final
{
    void visit(GPU::ShaderVisitor& visitor)
    {
        visitor("blocksHorizonColour", horizonColour);
        visitor("blocksSkyColour", skyColour);
        visitor("blocksZenithColour", zenithColour);
    }

    void set(const SkyGradient& gradient)
    {
        horizonColour = gradient.horizonColour;
        skyColour = gradient.skyColour;
        zenithColour = gradient.zenithColour;
    }

    GPU::Float3 colourToward(const GPU::Float3& direction) const
    {
        return Shading::gradientSky(
            direction, horizonColour, skyColour, zenithColour);
    }

    GPU::Uniform<GPU::Float3> horizonColour;
    GPU::Uniform<GPU::Float3> skyColour;
    GPU::Uniform<GPU::Float3> zenithColour;
};
} // namespace BlenderSupport::Blocks
