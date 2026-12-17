#pragma once

#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <eacp/GPU/GPU.h>

#include <optional>
#include <string>
#include <string_view>
#include <variant>

// What each golden image shows: the model, the camera, lights and options it
// is drawn with, and the image's size. The render suite compares the desktop
// backends against Goldens/<backend>/ through these, and the web's GoldenPage
// draws the same scenes in a browser.
namespace GoldenScenes
{
using namespace BlenderSupport;
using namespace BlenderSupport::Render;

// An orbit camera framing the model's bounds, turned and then moved in or out.
using FramedOrbit = OrbitFraming;

struct Scene
{
    Model model;
    std::variant<FramedOrbit, SceneCamera> camera;

    // Replaces the model's own lights when set.
    std::optional<Vector<PunctualLight>> lights;

    RenderOptions options;
    int width = 160;
    int height = 160;
};

struct SceneResult
{
    std::optional<Scene> scene;
    std::string error;
};

// Every golden's name; the Khronos samples' only where the build fetched them.
Vector<std::string> names();

SceneResult makeScene(std::string_view name);

// Draws a scene unmultisampled with the neutral environment. With
// BLENDER_SUPPORT_DRAWN_ENVIRONMENT_MIPS=1 its cube's mips are drawn from the
// equirect, as on the web, rather than generated on the GPU.
struct SceneView final : ModelImageView
{
    explicit SceneView(const Scene& scene);
};

eacp::Graphics::Image renderScene(const Scene& scene);

// The shadow suite's scene (makeGroundAndCube) seen from above.
SceneCamera overheadCamera();
RenderOptions shadowOptions(bool shadows);

constexpr auto shadowImageSize = 160;
} // namespace GoldenScenes
