#include "VaultView.h"

#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Core/Utils/Strings.h>

#include <utility>

namespace VaultDemo
{
namespace
{
int exhibitForKey(std::uint16_t keyCode)
{
    using namespace Graphics::KeyCode;

    constexpr auto keys =
        Array<std::uint16_t, 6> {Num1, Num2, Num3, Num4, Num5, Num6};

    for (int i = 0; i < static_cast<int>(keys.size()); ++i)
        if (keys[i] == keyCode)
            return i;

    return -1;
}

const char* onOff(bool on)
{
    return on ? "on" : "off";
}
} // namespace

VaultView::VaultView(const std::optional<FilePath>& file, VaultQuality qualityToUse)
    : quality(qualityToUse)
    , options(makeVaultOptions(qualityToUse))
{
    setSampleCount(1);
    setHandlesMouseEvents(true);
    setGrabsFocusOnMouseDown(true);
    renderer.setEnvironment(makeVaultEnvironment());

    auto loaded = file ? loadScene(importModel(*file), file->fileName())
                       : loadScene(importVault(), "Vault.glb");

    if (!loaded)
    {
        Console::print(Strings::format("Vault: {}", error));
        vault.setModel(makeMaterialGrid());
        camera.reset(vault.getModel(), vault.getGpuModel().bounds);
        sceneName = "Material grid (the vault did not load)";
    }

    // Temporal antialiasing settles over frames and auto-exposure adapts
    // over time, so the view draws continuously even while paused.
    setContinuous(true);
}

bool VaultView::loadScene(ImportResult result, const std::string& name)
{
    if (!result.model)
    {
        error = Strings::format("failed to load {}: {}", name, result.error);
        return false;
    }

    error.clear();
    sceneName = name;
    vault.setModel(std::move(*result.model));

    if (vault.hasAnimations())
    {
        vault.getPlayer().setLooping(true);
        vault.getPlayer().play(0);
        vault.refreshPose();
    }

    camera.reset(vault.getModel(), vault.getGpuModel().bounds);
    cut();

    const auto& lights = vault.getGpuModel().lights;
    Console::print(
        Strings::format("Vault: {} with {} light(s), {} clip(s){}, {} quality",
                        sceneName,
                        lights.size(),
                        vault.clipCount(),
                        camera.hasSceneCamera() ? " and a camera" : "",
                        qualityName(quality)));

    updateTitle();
    repaint();
    return true;
}

bool VaultView::isLoaded() const
{
    return error.empty();
}

const std::string& VaultView::loadError() const
{
    return error;
}

bool VaultView::hasFlyThrough() const
{
    return camera.hasSceneCamera() && vault.hasAnimations();
}

float VaultView::loopDuration() const
{
    return vault.hasAnimations() ? vault.getPlayer().getClipDuration(0) : 0.f;
}

float VaultView::loopTime() const
{
    return vault.hasAnimations() ? vault.getPlayer().getTime() : 0.f;
}

void VaultView::showLoopAt(float seconds)
{
    if (!vault.hasAnimations())
        return;

    auto& player = vault.getPlayer();
    player.setTime(seconds);
    player.pause();
    vault.refreshPose();
    cut();
    repaint();
}

bool VaultView::showExhibit(int index)
{
    const auto& exhibits = vaultExhibits();

    if (index < 0 || index >= exhibits.size())
        return false;

    auto closeUp =
        exhibitCamera(vault.getModel(), vault.nodeWorlds(), exhibits[index]);

    if (!closeUp)
        return false;

    camera.stopFollowing();
    camera.orbit = *closeUp;
    cut();
    updateTitle();
    repaint();
    return true;
}

void VaultView::followFlyThrough()
{
    camera.follow();

    if (vault.hasAnimations())
        vault.getPlayer().resume();

    cut();
    updateTitle();
}

void VaultView::cut()
{
    renderer.resetTemporalHistory();
}

SceneCamera VaultView::currentCamera() const
{
    return camera.current(vault.getModel(), vault.nodeWorlds());
}

std::string VaultView::statusLine() const
{
    auto cameraName = camera.isFollowing() ? "fly-through" : "orbit";
    auto playing = vault.hasAnimations() && vault.getPlayer().isPlaying();
    return Strings::format("The Vault - {} camera - {:.1f} / {:.0f} s{}",
                           cameraName,
                           loopTime(),
                           loopDuration(),
                           playing ? "" : " (paused)");
}

void VaultView::updateTitle()
{
    auto title = statusLine();

    if (title == shownTitle)
        return;

    shownTitle = title;

    if (auto* window = getWindow())
        window->setTitle(title);
}

void VaultView::useOrbitCamera()
{
    if (camera.isFollowing())
        cut();

    camera.takeOver(vault.getModel(), vault.nodeWorlds());
}

void VaultView::update(Threads::FrameTime time)
{
    if (time.delta > 0.0)
        options.autoExposure.deltaSeconds = static_cast<float>(time.delta);

    if (!vault.hasAnimations() || !vault.getPlayer().isPlaying())
        return;

    vault.update(static_cast<float>(time.delta));
    updateTitle();
}

void VaultView::render(GPU::Frame& frame)
{
    renderer.render(
        frame, vault.getGpuModel(), currentCamera(), options, vault.deformation());
}

void VaultView::mouseDown(const Graphics::MouseEvent& event)
{
    if (isReframeClick(event) && hasFlyThrough())
        followFlyThrough();
}

void VaultView::mouseDragged(const Graphics::MouseEvent& event)
{
    useOrbitCamera();
    dragOrbitCamera(camera.orbit, event, getLocalBounds().h);
    updateTitle();
}

void VaultView::mouseWheel(const Graphics::MouseEvent& event)
{
    useOrbitCamera();
    wheelOrbitCamera(camera.orbit, event);
}

void VaultView::mouseMagnify(const Graphics::MouseEvent& event)
{
    if (event.magnifyScale > 0.f)
    {
        useOrbitCamera();
        magnifyOrbitCamera(camera.orbit, event);
    }
}

void VaultView::keyDown(const Graphics::KeyEvent& event)
{
    using namespace Graphics::KeyCode;

    if (auto exhibit = exhibitForKey(event.keyCode); exhibit >= 0)
        showExhibit(exhibit);
    else if (event.keyCode == Space && vault.hasAnimations())
        vault.getPlayer().togglePlaying();
    else if (event.keyCode == F)
    {
        camera.toggle(vault.getModel(), vault.nodeWorlds());
        cut();
    }
    else if (event.keyCode == R)
    {
        camera.stopFollowing();
        camera.orbit.frame(vault.getGpuModel().bounds);
        cut();
    }
    else if (event.keyCode == S)
        options.shadows.enabled = !options.shadows.enabled;
    else if (event.keyCode == G)
        options.bloom.enabled = !options.bloom.enabled;
    else if (event.keyCode == A)
        options.temporalAntialiasing.enabled = !options.temporalAntialiasing.enabled;
    else if (event.keyCode == E)
        options.autoExposure.enabled = !options.autoExposure.enabled;
    else if (event.keyCode == C)
        options.colourGrading.enabled = !options.colourGrading.enabled;
    else if (event.keyCode == Equals)
        options.exposure = stepExposure(options.exposure, 0.5f);
    else if (event.keyCode == Minus)
        options.exposure = stepExposure(options.exposure, -0.5f);
    else
        return passKeyOn();

    Console::print(Strings::format(
        "Vault: shadows {}, bloom {}, TAA {}, auto-exposure {}, grading {}, "
        "exposure {:.2f}",
        onOff(options.shadows.enabled),
        onOff(options.bloom.enabled),
        onOff(options.temporalAntialiasing.enabled),
        onOff(options.autoExposure.enabled),
        onOff(options.colourGrading.enabled),
        options.exposure));
    updateTitle();
}
} // namespace VaultDemo
