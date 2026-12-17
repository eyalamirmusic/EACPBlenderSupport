#include "SceneSurfaceProgram.h"

#include <BlenderSupportBlocks/Mesh/MeshVertices.h>
#include <BlenderSupportBlocks/Shading/ToneCurve.h>

namespace BlocksSceneDemo
{
template <typename ShadowUniforms>
void SceneSurfaceProgramWith<ShadowUniforms>::define()
{
    using namespace eacp::GPU;
    namespace Shading = Blocks::Shading;

    auto position = vertexInput(&Blocks::PositionNormalVertex::position);
    auto normal = vertexInput(&Blocks::PositionNormalVertex::normal);
    auto instance = Blocks::pullInstanceTransform(*this);
    auto colour =
        instanceInput(&SceneInstance::colour, Blocks::instanceAttributesSlot);
    auto look = instanceInput(&SceneInstance::look, Blocks::instanceAttributesSlot);

    auto world = instance.point(position);
    setPosition(camera.viewProjection * float4(world, 1.f));

    auto surfaceWorld = varying(world);
    auto surfaceNormal = normalize(varying(instance.normal(normal)));
    auto surfaceColour = varying(colour);
    auto surfaceLook = varying(look);

    auto shadowFilter = Blocks::declareShadowFilter(*this);
    auto toneCurve = Blocks::declareToneCurve(*this);

    auto keyVisibility = Blocks::sampleShadow(
        *this, shadow, shadowFilter, surfaceWorld, surfaceNormal);

    auto lit = Shading::shadeStylised(light.values(),
                                      camera.eyePosition,
                                      {surfaceColour.xyz(),
                                       surfaceNormal,
                                       surfaceWorld,
                                       keyVisibility,
                                       surfaceLook.x(),
                                       surfaceLook.y()});

    auto glowing = mix(lit, surfaceColour.xyz(), surfaceLook.z());
    auto hazed =
        haze.applyTo(glowing, camera.eyePosition, surfaceWorld, surfaceColour.w());

    setFragment(float4(Blocks::applyToneCurve(toneCurve, hazed), 1.f));
}

template struct SceneSurfaceProgramWith<Blocks::ShadowReceiverUniforms>;
template struct SceneSurfaceProgramWith<Blocks::CascadedShadowReceiverUniforms>;
} // namespace BlocksSceneDemo
