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
struct FramedOrbit
{
    float yaw = 0.f;
    float pitch = 0.f;
    float zoom = 1.f;
};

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
struct SceneView final : eacp::GPU::GPUView
{
    explicit SceneView(const Scene& scene);

    void render(eacp::GPU::Frame& frame) override;

    GpuModel gpuModel;
    SceneCamera camera;
    RenderOptions options;
    Renderer renderer;
};

eacp::Graphics::Image renderScene(const Scene& scene);

// The shadow suite's scene: a 4 x 4 m ground at y = 0 and, unless asked not
// to, a 0.6 m cube floating with its centre at (0, 0.8, 0), seen from above.
Model groundAndCube(bool withCube = true);
PunctualLight sunLight(const Vec3& direction);
PunctualLight pointLightAt(const Vec3& position);
PunctualLight spotLightAt(const Vec3& position, const Vec3& target);
SceneCamera overheadCamera();
RenderOptions shadowOptions(bool shadows);

constexpr auto shadowImageSize = 160;
} // namespace GoldenScenes
