#include "CharacterView.h"

#include "FallbackCharacter.h"

#include <eacp/Core/App/App.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace AnimatedCharacterDemo
{
namespace
{
constexpr auto scrubStep = 1.f / 30.f;

std::optional<FilePath> firstModelFile(const Vector<std::string>& files)
{
    for (const auto& entry: files)
    {
        auto path = FilePath {entry};

        if (formatFromPath(path) != ModelFormat::Unknown)
            return path;
    }

    return std::nullopt;
}

int clipForDigit(std::uint16_t keyCode)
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
} // namespace

std::optional<FilePath> defaultCharacterFile()
{
#ifdef BLENDER_SAMPLE_DIRECTORY
    for (auto name: {"Fox.glb", "CesiumMan.glb"})
    {
        auto path = FilePath {BLENDER_SAMPLE_DIRECTORY} / name;

        if (Files::isFile(path))
            return path;
    }
#endif

    return std::nullopt;
}

CharacterView::CharacterView(const std::optional<FilePath>& file, int startClip)
    : firstClip(startClip)
{
    setSampleCount(1);
    setHandlesMouseEvents(true);
    setGrabsFocusOnMouseDown(true);
    setAcceptsFileDrops(true);

    auto chosen = file ? file : defaultCharacterFile();

    if (!chosen || !loadModelFile(*chosen))
        loadModel(makeFallbackCharacter(), "Fallback strip");
}

void CharacterView::loadModel(Model newModel, const std::string& name)
{
    model = std::move(newModel);
    modelName = name;
    gpuModel = GpuModel::upload(model);
    player.emplace(model);
    clipBefore = -1;

    Console::print(Strings::format(
        "AnimatedCharacter: {} with {} clip(s)", modelName, clipCount()));

    for (int i = 0; i < clipCount(); ++i)
        Console::print(Strings::format(
            "  {}: {} ({:.2f} s)", i + 1, clipName(i), player->getClipDuration(i)));

    if (clipCount() > 0)
        player->play(firstClip >= 0 && firstClip < clipCount() ? firstClip : 0);

    refreshPose();
    frameCamera();
    setContinuous(clipCount() > 0);
    updateTitle();
    repaint();
}

bool CharacterView::loadModelFile(const FilePath& path)
{
    auto result = importModel(path);

    if (!result.model)
    {
        Console::print(Strings::format(
            "AnimatedCharacter: failed to load {}: {}", path.str(), result.error));
        return false;
    }

    loadModel(std::move(*result.model), path.fileName());
    return true;
}

void CharacterView::openFilePicker()
{
    auto pickerOptions = Apps::FilePickerOptions {};
    pickerOptions.allowedExtensions = {"glb", "gltf"};
    pickerOptions.title = "Open an Animated glTF Character";

    Apps::chooseFileAsync(pickerOptions,
                          [this](const std::optional<std::string>& chosen)
                          {
                              if (chosen)
                                  loadModelFile(FilePath {*chosen});
                          });
}

int CharacterView::clipCount() const
{
    return model.animations.size();
}

std::string CharacterView::clipName(int clip) const
{
    if (clip < 0 || clip >= clipCount())
        return "(none)";

    const auto& name = model.animations[clip].name;
    return name.empty() ? Strings::format("Clip {}", clip + 1) : name;
}

void CharacterView::playClip(int clip)
{
    if (clip < 0 || clip >= clipCount())
        return;

    clipBefore = player->getClip();
    player->play(clip);
    refreshPose();
    updateTitle();
}

void CharacterView::crossfadeToClip(int clip)
{
    if (clip < 0 || clip >= clipCount() || clip == player->getClip())
        return;

    clipBefore = player->getClip();
    player->crossfadeTo(clip, crossfadeSeconds);
    refreshPose();
    updateTitle();
}

void CharacterView::showPoseAt(int clip, float seconds)
{
    if (clip >= 0 && clip < clipCount())
    {
        player->play(clip);
        player->pause();
        player->setTime(seconds);
    }

    refreshPose();
}

void CharacterView::refreshPose()
{
    if (clipCount() == 0)
        pose.update(model, restPose(model));
    else
        pose.update(model, player->evaluate(model));
}

void CharacterView::frameCamera()
{
    auto clip = player ? player->getClip() : -1;
    auto bounds = clip >= 0 ? animationBounds(model, clip) : gpuModel.bounds;
    camera.frame(bounds.empty() ? gpuModel.bounds : bounds);
    repaint();
}

std::string CharacterView::statusLine() const
{
    if (clipCount() == 0)
        return Strings::format("{} - no animations", modelName);

    auto clip = player->getClip();
    return Strings::format("{} - {} ({}/{}) {:.1f}/{:.1f} s x{:.2f}{}{}{}",
                           modelName,
                           clipName(clip),
                           clip + 1,
                           clipCount(),
                           player->getTime(),
                           player->getClipDuration(clip),
                           player->getSpeed(),
                           player->isPlaying() ? "" : " [paused]",
                           player->isLooping() ? "" : " [once]",
                           player->isCrossfading() ? " [crossfading]" : "");
}

void CharacterView::updateTitle()
{
    auto title = "Animated Character - " + statusLine();

    if (title == shownTitle)
        return;

    shownTitle = title;

    if (auto* window = getWindow())
        window->setTitle(title);
}

void CharacterView::update(Threads::FrameTime time)
{
    if (!player)
        return;

    player->update(static_cast<float>(time.delta));
    refreshPose();
    updateTitle();
}

void CharacterView::render(GPU::Frame& frame)
{
    auto deformation = pose.deformation();
    renderer.render(frame, gpuModel, camera, options, deformation);

    if (showSkeleton)
        drawSkeleton(frame);
}

void CharacterView::drawSkeleton(GPU::Frame& frame)
{
    if (model.skins.empty())
        return;

    auto worlds = pose.nodeWorlds();
    auto bones = boneSegments(model, worlds);
    auto joints = jointPositions(model, worlds);

    auto size = frame.pixelSize();
    auto aspect = size.y > 0.f ? size.x / size.y : 1.f;

    auto overlayOptions = skeletonOptions;
    overlayOptions.colorFormat = GPU::pixelFormatFor(frame.drawableFormat());
    overlayOptions.sampleCount = sampleCount();

    auto keepPicture = GPU::RenderPassDescriptor {};
    keepPicture.clear = false;
    auto pass = frame.beginPass(keepPicture);
    skeleton.draw(
        pass, bones, joints, camera.viewProjectionMatrix(aspect), overlayOptions);
}

void CharacterView::scrub(float seconds)
{
    if (clipCount() == 0)
        return;

    player->pause();
    player->setTime(player->getTime() + seconds);
    refreshPose();
    updateTitle();
    repaint();
}

void CharacterView::changeSpeed(float factor)
{
    if (!player)
        return;

    player->setSpeed(std::clamp(player->getSpeed() * factor, 1.f / 16.f, 16.f));
    updateTitle();
}

void CharacterView::mouseDown(const Graphics::MouseEvent& event)
{
    if (event.button == Graphics::MouseButton::Left && event.clickCount >= 2)
        frameCamera();
}

void CharacterView::mouseDragged(const Graphics::MouseEvent& event)
{
    auto isPan =
        event.button == Graphics::MouseButton::Middle
        || event.button == Graphics::MouseButton::Right
        || (event.button == Graphics::MouseButton::Left && event.modifiers.shift);

    if (isPan)
    {
        camera.pan(event.delta.x, event.delta.y, std::max(1.f, getLocalBounds().h));
        repaint();
        return;
    }

    if (event.button == Graphics::MouseButton::Left)
    {
        camera.orbit(event.delta.x, event.delta.y);
        repaint();
    }
}

void CharacterView::mouseWheel(const Graphics::MouseEvent& event)
{
    auto step =
        event.preciseScrolling ? event.delta.y * 0.01f : event.delta.y * 0.1f;
    camera.dolly(std::exp(-step));
    repaint();
}

void CharacterView::mouseMagnify(const Graphics::MouseEvent& event)
{
    if (event.magnifyScale > 0.f)
    {
        camera.dolly(1.f / event.magnifyScale);
        repaint();
    }
}

void CharacterView::keyDown(const Graphics::KeyEvent& event)
{
    using namespace Graphics::KeyCode;

    auto coarse = event.modifiers.shift ? 10.f : 1.f;
    auto digitClip = clipForDigit(event.keyCode);
    auto current = player ? player->getClip() : -1;
    auto count = std::max(clipCount(), 1);

    if (digitClip >= 0)
        playClip(digitClip);
    else if (event.keyCode == Space && player)
        player->isPlaying() ? player->pause() : player->resume();
    else if (event.keyCode == LeftArrow)
        scrub(-scrubStep * coarse);
    else if (event.keyCode == RightArrow)
        scrub(scrubStep * coarse);
    else if (event.keyCode == UpArrow)
        changeSpeed(1.25f);
    else if (event.keyCode == DownArrow)
        changeSpeed(0.8f);
    else if (event.keyCode == RightBracket)
        crossfadeToClip((current + 1) % count);
    else if (event.keyCode == LeftBracket)
        crossfadeToClip((current + count - 1) % count);
    else if (event.keyCode == C)
        crossfadeToClip(clipBefore);
    else if (event.keyCode == K)
        showSkeleton = !showSkeleton;
    else if (event.keyCode == L && player)
        player->setLooping(!player->isLooping());
    else if (event.keyCode == R)
        frameCamera();
    else if (event.keyCode == O)
        openFilePicker();
    else
        return passKeyOn();

    updateTitle();
    repaint();
}

bool CharacterView::fileDragEnter(const Vector<std::string>& files, Graphics::Point)
{
    return firstModelFile(files).has_value();
}

bool CharacterView::fileDragMove(const Vector<std::string>& files, Graphics::Point)
{
    return firstModelFile(files).has_value();
}

void CharacterView::filesDropped(const Vector<std::string>& files, Graphics::Point)
{
    if (auto path = firstModelFile(files))
        loadModelFile(*path);
}
} // namespace AnimatedCharacterDemo
