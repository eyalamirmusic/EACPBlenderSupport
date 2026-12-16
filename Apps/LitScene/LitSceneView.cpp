#include "LitSceneView.h"

#include <eacp/Core/App/App.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace LitSceneDemo
{
namespace
{
// Low enough that the punctual lights, and so their shadows, dominate.
constexpr auto roomEnvironmentIntensity = 0.15f;
constexpr auto roomExposure = 0.6f;

std::optional<FilePath> firstSceneFile(const Vector<std::string>& files)
{
    for (const auto& entry: files)
    {
        auto path = FilePath {entry};

        if (formatFromPath(path) != ModelFormat::Unknown)
            return path;
    }

    return std::nullopt;
}

int lightForDigit(std::uint16_t keyCode)
{
    constexpr Array<std::uint16_t, 9> digits {Graphics::KeyCode::Num1,
                                              Graphics::KeyCode::Num2,
                                              Graphics::KeyCode::Num3,
                                              Graphics::KeyCode::Num4,
                                              Graphics::KeyCode::Num5,
                                              Graphics::KeyCode::Num6,
                                              Graphics::KeyCode::Num7,
                                              Graphics::KeyCode::Num8,
                                              Graphics::KeyCode::Num9};

    for (int i = 0; i < static_cast<int>(digits.size()); ++i)
        if (digits[i] == keyCode)
            return i;

    return -1;
}

const char* lightTypeName(LightType type)
{
    switch (type)
    {
        case LightType::Directional:
            return "directional";
        case LightType::Point:
            return "point";
        case LightType::Spot:
            return "spot";
    }

    return "light";
}

int firstCameraNode(const Model& model)
{
    auto nodes = cameraNodes(model);
    return nodes.empty() ? -1 : nodes.front();
}
} // namespace

std::optional<FilePath> defaultSceneFile()
{
#ifdef BLENDER_OWN_ASSET_DIRECTORY
    auto path = FilePath {BLENDER_OWN_ASSET_DIRECTORY} / "LitRoom.glb";

    if (Files::isFile(path))
        return path;
#endif

    return std::nullopt;
}

LitSceneView::LitSceneView(const std::optional<FilePath>& file)
{
    setSampleCount(1);
    setHandlesMouseEvents(true);
    setGrabsFocusOnMouseDown(true);
    setAcceptsFileDrops(true);

    options.shadows.enabled = true;
    options.environmentIntensity = roomEnvironmentIntensity;
    options.exposure = roomExposure;
    renderer.setEnvironment(EnvironmentLighting::neutral());

    auto chosen = file ? file : defaultSceneFile();

    if (!chosen || !loadSceneFile(*chosen))
        loadScene(makeMaterialGrid(), "Material grid (no LitRoom.glb found)");
}

void LitSceneView::loadScene(Model newModel, const std::string& name)
{
    model = std::move(newModel);
    sceneName = name;
    gpuModel = GpuModel::upload(model);
    cameraNode = firstCameraNode(model);
    player.emplace(model);

    if (!model.animations.empty())
        player->play(0);

    orbit.frame(gpuModel.bounds);
    flyingThrough = cameraNode >= 0;
    setContinuous(hasFlyThrough());

    Console::print(Strings::format("LitScene: {} with {} light(s){}",
                                   sceneName,
                                   gpuModel.lights.size(),
                                   cameraNode >= 0 ? " and a camera" : ""));

    for (int i = 0; i < gpuModel.lights.size(); ++i)
        Console::print(Strings::format("  {}: {} light, {:.2f}",
                                       i + 1,
                                       lightTypeName(gpuModel.lights[i].type),
                                       gpuModel.lights[i].intensity));

    updateTitle();
    repaint();
}

bool LitSceneView::loadSceneFile(const FilePath& path)
{
    auto result = importModel(path);

    if (!result.model)
    {
        Console::print(Strings::format(
            "LitScene: failed to load {}: {}", path.str(), result.error));
        return false;
    }

    loadScene(std::move(*result.model), path.fileName());
    return true;
}

void LitSceneView::openFilePicker()
{
    auto pickerOptions = Apps::FilePickerOptions {};
    pickerOptions.allowedExtensions = {"glb", "gltf", "obj", "blend"};
    pickerOptions.title = "Open a Scene";

    Apps::chooseFileAsync(pickerOptions,
                          [this](const std::optional<std::string>& chosen)
                          {
                              if (chosen)
                                  loadSceneFile(FilePath {*chosen});
                          });
}

bool LitSceneView::hasFlyThrough() const
{
    return cameraNode >= 0 && !model.animations.empty();
}

float LitSceneView::flyThroughDuration() const
{
    return hasFlyThrough() ? player->getClipDuration(0) : 0.f;
}

void LitSceneView::showFlyThroughAt(float seconds)
{
    if (!player || model.animations.empty())
        return;

    player->setTime(seconds);
    player->pause();
    flyingThrough = cameraNode >= 0;
    repaint();
}

SceneCamera LitSceneView::currentCamera() const
{
    if (!flyingThrough || cameraNode < 0)
        return orbit.sceneCamera();

    auto worlds = player ? worldMatrices(model, player->evaluate(model))
                         : worldMatrices(model);
    const auto& node = model.nodes[cameraNode];
    return cameraFromNode(model.cameras[node.cameraIndex], worlds[cameraNode]);
}

void LitSceneView::toggleLightShadow(int lightIndex)
{
    if (lightIndex < 0 || lightIndex >= gpuModel.lights.size())
        return;

    auto& light = gpuModel.lights[lightIndex];
    light.castsShadows = !light.castsShadows;
    Console::print(Strings::format("LitScene: light {} {} shadows",
                                   lightIndex + 1,
                                   light.castsShadows ? "casts" : "casts no"));
}

std::string LitSceneView::statusLine() const
{
    auto camera = flyingThrough && cameraNode >= 0 ? "fly-through" : "orbit";
    auto time = player && hasFlyThrough() ? player->getTime() : 0.f;
    return Strings::format("Lit Scene - {} - {} camera {:.1f} s - shadows {}",
                           sceneName,
                           camera,
                           time,
                           options.shadows.enabled ? "on" : "off");
}

void LitSceneView::updateTitle()
{
    auto title = statusLine();

    if (title == shownTitle)
        return;

    shownTitle = title;

    if (auto* window = getWindow())
        window->setTitle(title);
}

void LitSceneView::useOrbitCamera()
{
    if (!flyingThrough)
        return;

    auto camera = currentCamera();
    auto forward = camera.forward();
    orbit.target = camera.eye + forward * orbit.distance;
    orbit.yaw = std::atan2(-forward.x, -forward.z);
    orbit.pitch = std::asin(std::clamp(-forward.y, -1.f, 1.f));
    flyingThrough = false;
}

void LitSceneView::update(Threads::FrameTime time)
{
    if (!player || !flyingThrough)
        return;

    player->update(static_cast<float>(time.delta));
    updateTitle();
}

void LitSceneView::render(GPU::Frame& frame)
{
    renderer.render(frame, gpuModel, currentCamera(), options);
}

void LitSceneView::mouseDown(const Graphics::MouseEvent& event)
{
    if (event.button == Graphics::MouseButton::Left && event.clickCount >= 2)
    {
        flyingThrough = false;
        orbit.frame(gpuModel.bounds);
        repaint();
    }
}

void LitSceneView::mouseDragged(const Graphics::MouseEvent& event)
{
    useOrbitCamera();

    auto isPan =
        event.button == Graphics::MouseButton::Middle
        || event.button == Graphics::MouseButton::Right
        || (event.button == Graphics::MouseButton::Left && event.modifiers.shift);

    if (isPan)
        orbit.pan(event.delta.x, event.delta.y, std::max(1.f, getLocalBounds().h));
    else if (event.button == Graphics::MouseButton::Left)
        orbit.orbit(event.delta.x, event.delta.y);

    updateTitle();
    repaint();
}

void LitSceneView::mouseWheel(const Graphics::MouseEvent& event)
{
    useOrbitCamera();
    auto step =
        event.preciseScrolling ? event.delta.y * 0.01f : event.delta.y * 0.1f;
    orbit.dolly(std::exp(-step));
    repaint();
}

void LitSceneView::mouseMagnify(const Graphics::MouseEvent& event)
{
    if (event.magnifyScale > 0.f)
    {
        useOrbitCamera();
        orbit.dolly(1.f / event.magnifyScale);
        repaint();
    }
}

void LitSceneView::keyDown(const Graphics::KeyEvent& event)
{
    using namespace Graphics::KeyCode;

    auto digit = lightForDigit(event.keyCode);

    if (digit >= 0)
        toggleLightShadow(digit);
    else if (event.keyCode == Space && player)
        player->isPlaying() ? player->pause() : player->resume();
    else if (event.keyCode == F)
        flyingThrough = !flyingThrough && cameraNode >= 0;
    else if (event.keyCode == S)
        options.shadows.enabled = !options.shadows.enabled;
    else if (event.keyCode == E)
        options.environmentIntensity =
            options.environmentIntensity > 0.f ? 0.f : roomEnvironmentIntensity;
    else if (event.keyCode == Equals)
        options.exposure = std::min(options.exposure * std::sqrt(2.f), 256.f);
    else if (event.keyCode == Minus)
        options.exposure = std::max(options.exposure / std::sqrt(2.f), 1.f / 256.f);
    else if (event.keyCode == R)
    {
        flyingThrough = false;
        orbit.frame(gpuModel.bounds);
    }
    else if (event.keyCode == O)
        openFilePicker();
    else
        return passKeyOn();

    updateTitle();
    repaint();
}

bool LitSceneView::fileDragEnter(const Vector<std::string>& files, Graphics::Point)
{
    return firstSceneFile(files).has_value();
}

bool LitSceneView::fileDragMove(const Vector<std::string>& files, Graphics::Point)
{
    return firstSceneFile(files).has_value();
}

void LitSceneView::filesDropped(const Vector<std::string>& files, Graphics::Point)
{
    if (auto path = firstSceneFile(files))
        loadSceneFile(*path);
}
} // namespace LitSceneDemo
