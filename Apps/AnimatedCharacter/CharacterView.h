#pragma once

#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <eacp/GPU/GPU.h>
#include <eacp/Graphics/Graphics.h>

#include <optional>
#include <string>

namespace AnimatedCharacterDemo
{
using namespace eacp;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;

// Fox, then CesiumMan, from the Khronos samples the tests fetch, when there.
std::optional<FilePath> defaultCharacterFile();

// Plays a skinned, morphing glTF character. Space pauses, the arrows scrub
// (left/right) and change speed (up/down), 1-9 cut to a clip, [ and ] crossfade
// to the previous or next clip, C crossfades back to the clip before, K shows
// the skeleton, L toggles looping, R frames the model, O opens a file.
struct CharacterView final : GPU::GPUView
{
    // startClip is zero-based; one out of range plays the first clip.
    explicit CharacterView(const std::optional<FilePath>& file = {},
                           int startClip = 0);

    void loadModel(Model newModel, const std::string& name);
    bool loadModelFile(const FilePath& path);
    void openFilePicker();

    void playClip(int clip);
    void crossfadeToClip(int clip);
    void showPoseAt(int clip, float seconds);
    void refreshPose();
    void frameCamera();

    int clipCount() const;
    std::string clipName(int clip) const;
    std::string statusLine() const;

    void update(Threads::FrameTime time) override;
    void render(GPU::Frame& frame) override;
    void drawSkeleton(GPU::Frame& frame);

    void mouseDown(const Graphics::MouseEvent& event) override;
    void mouseDragged(const Graphics::MouseEvent& event) override;
    void mouseWheel(const Graphics::MouseEvent& event) override;
    void mouseMagnify(const Graphics::MouseEvent& event) override;
    void keyDown(const Graphics::KeyEvent& event) override;

    bool fileDragEnter(const Vector<std::string>& files, Graphics::Point) override;
    bool fileDragMove(const Vector<std::string>& files, Graphics::Point) override;
    void filesDropped(const Vector<std::string>& files, Graphics::Point) override;

    Model model;
    std::string modelName;
    GpuModel gpuModel;
    std::optional<AnimationPlayer> player;
    PoseDeformation pose;
    OrbitCamera camera;
    RenderOptions options;
    Renderer renderer;
    SkeletonOverlay skeleton;
    SkeletonOverlayOptions skeletonOptions;
    bool showSkeleton = true;
    float crossfadeSeconds = 0.4f;
    int clipBefore = -1;
    int firstClip = 0;

private:
    void scrub(float seconds);
    void changeSpeed(float factor);
    void updateTitle();

    std::string shownTitle;
};
} // namespace AnimatedCharacterDemo
