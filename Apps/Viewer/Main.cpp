#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <eacp/Core/App/App.h>
#include <eacp/Core/App/Args.h>
#include <eacp/Core/Threads/EventLoop.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Core/Utils/TemporaryFile.h>
#include <eacp/Core/Utils/Time.h>
#include <eacp/GPU/GPU.h>
#include <eacp/Graphics/Graphics.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace ViewerDemo
{
using namespace eacp;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;

namespace
{
void appendFace(Primitive& primitive,
                const Array<Vec3, 4>& positions,
                const Vec3& normal,
                const Vec4& colour)
{
    auto base = static_cast<std::uint32_t>(primitive.vertices.size());
    constexpr Array<Vec2, 4> uvs {{{0.f, 0.f}, {1.f, 0.f}, {1.f, 1.f}, {0.f, 1.f}}};

    for (int i = 0; i < 4; ++i)
    {
        auto vertex = Vertex {};
        vertex.position = positions[i];
        vertex.normal = normal;
        vertex.uv0 = uvs[i];
        vertex.colour = colour;
        primitive.vertices.add(vertex);
        primitive.bounds.include(vertex.position);
    }

    primitive.indices.add({base, base + 1, base + 2, base, base + 2, base + 3});
}

Model makeFallbackCube()
{
    auto model = Model {};

    auto material = Material {};
    material.name = "FallbackCube";
    material.roughnessFactor = 0.6f;
    material.metallicFactor = 0.f;
    model.materials.add(material);

    auto primitive = Primitive {};
    primitive.materialIndex = 0;

    appendFace(primitive,
               {{{-0.5f, -0.5f, 0.5f},
                 {0.5f, -0.5f, 0.5f},
                 {0.5f, 0.5f, 0.5f},
                 {-0.5f, 0.5f, 0.5f}}},
               {0.f, 0.f, 1.f},
               {0.85f, 0.35f, 0.30f, 1.f});

    appendFace(primitive,
               {{{0.5f, -0.5f, -0.5f},
                 {-0.5f, -0.5f, -0.5f},
                 {-0.5f, 0.5f, -0.5f},
                 {0.5f, 0.5f, -0.5f}}},
               {0.f, 0.f, -1.f},
               {0.30f, 0.72f, 0.85f, 1.f});

    appendFace(primitive,
               {{{0.5f, -0.5f, 0.5f},
                 {0.5f, -0.5f, -0.5f},
                 {0.5f, 0.5f, -0.5f},
                 {0.5f, 0.5f, 0.5f}}},
               {1.f, 0.f, 0.f},
               {0.36f, 0.78f, 0.42f, 1.f});

    appendFace(primitive,
               {{{-0.5f, -0.5f, -0.5f},
                 {-0.5f, -0.5f, 0.5f},
                 {-0.5f, 0.5f, 0.5f},
                 {-0.5f, 0.5f, -0.5f}}},
               {-1.f, 0.f, 0.f},
               {0.84f, 0.40f, 0.78f, 1.f});

    appendFace(primitive,
               {{{-0.5f, 0.5f, 0.5f},
                 {0.5f, 0.5f, 0.5f},
                 {0.5f, 0.5f, -0.5f},
                 {-0.5f, 0.5f, -0.5f}}},
               {0.f, 1.f, 0.f},
               {0.92f, 0.76f, 0.28f, 1.f});

    appendFace(primitive,
               {{{-0.5f, -0.5f, -0.5f},
                 {0.5f, -0.5f, -0.5f},
                 {0.5f, -0.5f, 0.5f},
                 {-0.5f, -0.5f, 0.5f}}},
               {0.f, -1.f, 0.f},
               {0.34f, 0.46f, 0.88f, 1.f});

    auto mesh = Mesh {};
    mesh.name = "Cube";
    mesh.bounds = primitive.bounds;
    mesh.primitives.add(std::move(primitive));
    model.bounds = mesh.bounds;
    model.meshes.add(std::move(mesh));

    auto node = Node {};
    node.name = "Cube";
    node.meshIndex = 0;
    model.nodes.add(std::move(node));

    auto scene = Scene {};
    scene.name = "Default";
    scene.roots.add(0);
    model.scenes.add(std::move(scene));
    model.defaultScene = 0;

    return model;
}

bool isEnvironmentFile(const FilePath& path)
{
    return path.hasExtension("hdr");
}

bool isModelFile(const FilePath& path)
{
    return formatFromPath(path) != ModelFormat::Unknown;
}

// A .gltf's buffers and images are picked with it, since a page reads only the
// files it is handed, each pick copied into a folder of its own.
Vector<std::string> pickableExtensions()
{
    return {
        "glb", "gltf", "obj", "mtl", "blend", "hdr", "bin", "png", "jpg", "jpeg"};
}

struct ViewerFiles
{
    std::optional<FilePath> model;
    std::optional<FilePath> environment;

    // A folder (or file) to watch in place of `model`: the live-link folder.
    std::optional<FilePath> watch;
    FilePath blender;
    bool shadows = false;

    bool empty() const { return !model && !environment; }
};

LiveModelOptions liveOptionsFor(const ViewerFiles& files)
{
    auto options = LiveModelOptions {};
    options.blend.blender.explicitPath = files.blender;
    return options;
}

ViewerFiles sortFiles(const Vector<FilePath>& files)
{
    auto sorted = ViewerFiles {};

    for (const auto& path: files)
    {
        if (!sorted.model && isModelFile(path))
            sorted.model = path;
        else if (!sorted.environment && isEnvironmentFile(path))
            sorted.environment = path;
    }

    return sorted;
}

ViewerFiles sortFiles(const Vector<std::string>& files)
{
    auto paths = Vector<FilePath> {};

    for (const auto& entry: files)
        paths.add(FilePath {entry});

    return sortFiles(paths);
}

bool isNearColor(const Graphics::Color& actual,
                 const Graphics::Color& expected,
                 float tolerance)
{
    return std::abs(actual.r - expected.r) <= tolerance
           && std::abs(actual.g - expected.g) <= tolerance
           && std::abs(actual.b - expected.b) <= tolerance;
}
} // namespace

struct ViewerView final : GPU::GPUView
{
    explicit ViewerView(const ViewerFiles& initialFiles = {}, int samples = 4)
        : live(liveOptionsFor(initialFiles))
    {
        setSampleCount(1);
        options.sampleCount = samples;
        options.shadows.enabled = initialFiles.shadows;
        setHandlesMouseEvents(true);
        setGrabsFocusOnMouseDown(true);
        setAcceptsFileDrops(true);

        live.onUpdate = [this](const LiveModelUpdate& update)
        { modelUpdated(update); };
        live.onError = [this](const std::string& error) { reportError(error); };

        if (initialFiles.watch)
            watch(*initialFiles.watch);
        else if (initialFiles.model)
            openModelFile(*initialFiles.model);

        if (live.getShownPath().empty())
            showModel(makeFallbackCube(), false);

        if (initialFiles.environment)
            loadEnvironmentFile(*initialFiles.environment);
    }

    void showModel(const Model& modelToShow, bool keepCamera)
    {
        auto clip = keepCamera && player ? player->getClip() : 0;

        model = modelToShow;
        gpuModel = GpuModel::upload(model);
        player.emplace(model);
        playClip(clip);

        if (!keepCamera)
            camera.frame(gpuModel.bounds);

        setContinuous(!model.animations.empty());
        repaint();
    }

    // A reload keeps the camera (and the clip), so an edit saved in Blender
    // shows up where the user was looking.
    void modelUpdated(const LiveModelUpdate& update)
    {
        showModel(update.model, update.reloaded);

        if (update.reloaded)
            ++reloadCount;

        Console::print(Strings::format("Viewer: {} {}",
                                       update.reloaded ? "reloaded" : "showing",
                                       update.path.str()));

        if (auto* window = getWindow())
            window->setTitle(Strings::format("Blender Model Viewer - {}",
                                             update.path.fileName()));
    }

    void reportError(const std::string& error)
    {
        ++errorCount;
        Console::print(Strings::format("Viewer: failed to load {}", error));
    }

    void watch(const FilePath& fileOrFolder)
    {
        live.open(fileOrFolder);
        Console::print(Strings::format("Viewer: watching {}", fileOrFolder.str()));
    }

    // The file is watched from then on: saving it again reloads it.
    void openModelFile(const FilePath& path)
    {
        live.open(path);

        if (live.isConverting())
            Console::print(Strings::format("Viewer: exporting {} through Blender",
                                           path.fileName()));
    }

    void playClip(int clip)
    {
        if (model.animations.empty())
        {
            pose.update(model, restPose(model));
            return;
        }

        auto count = model.animations.size();
        auto wrappedClip = ((clip % count) + count) % count;
        player->play(wrappedClip);
        player->setLooping(true);
        pose.update(model, player->evaluate(model));

        const auto& name = model.animations[wrappedClip].name;
        Console::print(Strings::format("Viewer: clip {}/{} {}",
                                       wrappedClip + 1,
                                       count,
                                       name.empty() ? "(unnamed)" : name));
    }

    void togglePlayback()
    {
        if (!player || model.animations.empty())
            return;

        if (player->isPlaying())
            player->pause();
        else
            player->resume();

        setContinuous(player->isPlaying());
    }

    void update(Threads::FrameTime time) override
    {
        if (!player || model.animations.empty())
            return;

        player->update(static_cast<float>(time.delta));
        pose.update(model, player->evaluate(model));
    }

    void loadFiles(const ViewerFiles& files)
    {
        if (files.model)
            openModelFile(*files.model);

        if (files.environment)
            loadEnvironmentFile(*files.environment);
    }

    bool loadEnvironmentFile(const FilePath& path)
    {
        auto image = loadHdr(path);

        if (!image)
        {
            Console::print(Strings::format("Viewer: failed to load environment {}",
                                           path.str()));
            return false;
        }

        renderer.setEnvironment(EnvironmentLighting::fromHdr(*image));
        options.showSky = true;
        Console::print(Strings::format("Viewer: environment {}", path.fileName()));
        repaint();
        return true;
    }

    void openFilePicker()
    {
        auto pickerOptions = Apps::FilePickerOptions {};
        pickerOptions.allowedExtensions = pickableExtensions();
        pickerOptions.title = "Open glTF, OBJ or .blend Model or HDR Environment";
        pickerOptions.allowMultiple = true;

        Apps::chooseFilesAsync(pickerOptions,
                               [this](const Vector<std::string>& chosen)
                               { loadFiles(sortFiles(chosen)); });
    }

    void mouseDown(const Graphics::MouseEvent& event) override
    {
        if (event.button == Graphics::MouseButton::Left && event.clickCount >= 2)
        {
            camera.frame(gpuModel.bounds);
            repaint();
        }
    }

    void mouseDragged(const Graphics::MouseEvent& event) override
    {
        auto isPan = event.button == Graphics::MouseButton::Middle
                     || event.button == Graphics::MouseButton::Right
                     || (event.button == Graphics::MouseButton::Left
                         && event.modifiers.shift);

        if (isPan)
        {
            auto height = std::max(1.f, getLocalBounds().h);
            camera.pan(event.delta.x, event.delta.y, height);
            repaint();
            return;
        }

        if (event.button == Graphics::MouseButton::Left)
        {
            camera.orbit(event.delta.x, event.delta.y);
            repaint();
        }
    }

    void mouseWheel(const Graphics::MouseEvent& event) override
    {
        auto step =
            event.preciseScrolling ? event.delta.y * 0.01f : event.delta.y * 0.1f;
        camera.dolly(std::exp(-step));
        repaint();
    }

    void mouseMagnify(const Graphics::MouseEvent& event) override
    {
        if (event.magnifyScale > 0.f)
        {
            camera.dolly(1.f / event.magnifyScale);
            repaint();
        }
    }

    void keyDown(const Graphics::KeyEvent& event) override
    {
        if (event.keyCode == Graphics::KeyCode::R)
        {
            camera.frame(gpuModel.bounds);
            repaint();
        }
        else if (event.keyCode == Graphics::KeyCode::L)
        {
            options.unlit = !options.unlit;
            repaint();
        }
        else if (event.keyCode == Graphics::KeyCode::O)
        {
            openFilePicker();
        }
        else if (event.keyCode == Graphics::KeyCode::B)
        {
            options.showSky = !options.showSky;
            Console::print(Strings::format(
                "Viewer: background {}", options.showSky ? "sky" : "clear colour"));
            repaint();
        }
        else if (event.keyCode == Graphics::KeyCode::S)
        {
            options.shadows.enabled = !options.shadows.enabled;
            Console::print(Strings::format("Viewer: shadows {}",
                                           options.shadows.enabled ? "on" : "off"));
            repaint();
        }
        else if (event.keyCode == Graphics::KeyCode::Equals)
        {
            changeExposure(0.5f);
        }
        else if (event.keyCode == Graphics::KeyCode::Minus)
        {
            changeExposure(-0.5f);
        }
        else if (event.keyCode == Graphics::KeyCode::Space)
        {
            togglePlayback();
        }
        else if (event.keyCode == Graphics::KeyCode::N && player)
        {
            playClip(player->getClip() + 1);
            repaint();
        }
        else if (event.keyCode == Graphics::KeyCode::T)
        {
            options.tonemapper = nextTonemapper(options.tonemapper);
            Console::print(Strings::format("Viewer: tonemapper {}",
                                           tonemapperName(options.tonemapper)));
            repaint();
        }
        else
        {
            passKeyOn();
        }
    }

    bool fileDragEnter(const Vector<std::string>& files, Graphics::Point) override
    {
        return !sortFiles(files).empty();
    }

    bool fileDragMove(const Vector<std::string>& files, Graphics::Point) override
    {
        return !sortFiles(files).empty();
    }

    void filesDropped(const Vector<std::string>& files, Graphics::Point) override
    {
        loadFiles(sortFiles(files));
    }

    void changeExposure(float stops)
    {
        options.exposure =
            std::clamp(options.exposure * std::exp2(stops), 1.f / 256.f, 256.f);
        Console::print(Strings::format("Viewer: exposure {:.3f}", options.exposure));
        repaint();
    }

    void render(GPU::Frame& frame) override
    {
        auto deformation = pose.deformation();
        renderer.render(frame, gpuModel, camera, options, deformation);
    }

    Model model;
    std::optional<AnimationPlayer> player;
    PoseDeformation pose;
    GpuModel gpuModel;
    OrbitCamera camera;
    RenderOptions options;
    Renderer renderer;
    LiveModel live;
    int reloadCount = 0;
    int errorCount = 0;
};

// The share of the image that is not the background: the model's coverage.
float litFraction(const Graphics::Image& image, const Graphics::Color& background)
{
    auto lit = 0;

    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (!isNearColor(image.at(x, y), background, 0.03f))
                ++lit;

    auto total = std::max(image.width() * image.height(), 1);
    return static_cast<float>(lit) / static_cast<float>(total);
}

// Passes when the corner shows the background and the model covers a visible
// part of the frame. The centre alone is not required to be lit: a model
// with a hole there (AlphaMaskAndBlend's mask cut-out) shows the background.
int runCheck(const ViewerFiles& files)
{
    constexpr auto minimumLitFraction = 0.02f;

    if (!GPU::Device::shared().isValid())
    {
        Console::print("Viewer --check: no GPU device");
        return 1;
    }

    auto view = ViewerView {files, 4};
    view.options.showSky = false;
    view.setBounds({0.f, 0.f, 256.f, 256.f});

    auto image = view.renderToImage(1.f);

    if (!image.isValid())
    {
        Console::print("Viewer --check: renderToImage returned an invalid image");
        return 1;
    }

    auto background = displayedBackground(view.options);
    auto center = image.at(image.width() / 2, image.height() / 2);
    auto corner = image.at(2, 2);
    auto centerLit = !isNearColor(center, background, 0.03f);
    auto cornerClear = isNearColor(corner, background, 0.03f);
    auto coverage = litFraction(image, background);
    auto passed = cornerClear && coverage >= minimumLitFraction;

    Console::print(
        Strings::format("Viewer --check: {}x{} center=({:.2f},{:.2f},{:.2f}){} "
                        "corner=({:.2f},{:.2f},{:.2f}) lit={:.1f}% [{}]",
                        image.width(),
                        image.height(),
                        center.r,
                        center.g,
                        center.b,
                        centerLit ? "" : " (background: a hole in the model)",
                        corner.r,
                        corner.g,
                        corner.b,
                        coverage * 100.f,
                        passed ? "PASS" : "FAIL"));

    return passed ? 0 : 1;
}

bool sameCamera(const OrbitCamera& a, const OrbitCamera& b)
{
    return a.target == b.target && a.yaw == b.yaw && a.pitch == b.pitch
           && a.distance == b.distance;
}

bool showsModel(const Model& shown, const Model& expected)
{
    return shown.meshes.size() == expected.meshes.size()
           && shown.materials.size() == expected.materials.size()
           && shown.bounds == expected.bounds;
}

// Hot reload, headless: the Viewer shows a copy of `first`, the camera is
// moved, then the copy is overwritten with `second`, half of it first. The
// half-written file must leave the model and camera alone, and the complete
// one must replace the model within two seconds with the camera untouched.
int runCheckReload(const FilePath& first, const FilePath& second)
{
    constexpr auto maximumLatencyMs = 2000.0;
    constexpr auto minimumLitFraction = 0.02f;

    if (!GPU::Device::shared().isValid())
    {
        Console::print("Viewer --check-reload: no GPU device");
        return 1;
    }

    auto expected = importModel(second);

    if (!expected.model)
    {
        Console::print(Strings::format("Viewer --check-reload: {}", expected.error));
        return 1;
    }

    auto folder = eacp::TemporaryFile {};
    Files::createDirectories(folder.path());
    auto shown = folder.path() / ("live" + first.extension());
    Files::copyFile(first, shown);

    auto files = ViewerFiles {};
    files.model = shown;
    auto view = ViewerView {files, 1};
    view.options.showSky = false;
    view.setBounds({0.f, 0.f, 256.f, 256.f});

    if (view.live.getShownPath() != shown)
    {
        Console::print("Viewer --check-reload: the first model did not load");
        return 1;
    }

    view.camera.orbit(60.f, -25.f);
    view.camera.dolly(0.8f);
    view.camera.pan(12.f, -7.f, 256.f);
    auto cameraBefore = view.camera;

    auto bytes = Files::readFile(second);
    Files::writeFile(shown, std::string_view {bytes}.substr(0, bytes.size() / 2));

    auto partialSeen = Threads::runEventLoopUntil(
        [&] { return view.errorCount > 0 || view.reloadCount > 0; },
        Time::MS {5000});
    auto partialIgnored = partialSeen && view.errorCount > 0 && view.reloadCount == 0
                          && sameCamera(view.camera, cameraBefore);

    auto sinceWrite = Time::Stopwatch {};
    Files::writeFile(shown, bytes);
    auto reloaded = Threads::runEventLoopUntil([&] { return view.reloadCount > 0; },
                                               Time::MS {5000});
    auto latencyMs = sinceWrite.elapsedMilliseconds();

    auto cameraKept = sameCamera(view.camera, cameraBefore);
    auto modelReplaced = showsModel(view.model, *expected.model);

    view.camera.frame(view.gpuModel.bounds);
    auto image = view.renderToImage(1.f);
    auto coverage = image.isValid()
                        ? litFraction(image, displayedBackground(view.options))
                        : 0.f;

    auto passed = partialIgnored && reloaded && latencyMs < maximumLatencyMs
                  && cameraKept && modelReplaced && coverage >= minimumLitFraction;

    Console::print(Strings::format(
        "Viewer --check-reload: partial write ignored={} reloaded={} in {:.0f} ms "
        "camera kept={} model replaced={} lit={:.1f}% [{}]",
        partialIgnored,
        reloaded,
        latencyMs,
        cameraKept,
        modelReplaced,
        coverage * 100.f,
        passed ? "PASS" : "FAIL"));

    return passed ? 0 : 1;
}

double epochMilliseconds()
{
    using Milliseconds = std::chrono::duration<double, std::milli>;
    return Milliseconds {std::chrono::system_clock::now().time_since_epoch()}
        .count();
}

// Live link, headless: watches `folder` while something else (Blender with
// the eacp_live_link add-on, driven by Tools/blender/measure_live_link.py)
// exports into it. The first model shown frames the camera, which is then
// moved; each of the next `reloads` exports must reload in place with the
// camera untouched and no failed import (the add-on renames finished files
// into place). Every update prints its wall-clock time, in milliseconds since
// the epoch, so the driver can subtract the time it saved at.
int runCheckLiveLink(const FilePath& folder, int reloads)
{
    constexpr auto minimumLitFraction = 0.02f;
    constexpr auto timeout = Time::MS {120000};

    if (!GPU::Device::shared().isValid())
    {
        Console::print("Viewer --check-live-link: no GPU device");
        return 1;
    }

    auto files = ViewerFiles {};
    files.watch = folder;
    auto view = ViewerView {files, 1};
    view.options.showSky = false;
    view.setBounds({0.f, 0.f, 256.f, 256.f});

    auto updates = 0;
    auto camerasKept = true;
    auto cameraBefore = std::optional<OrbitCamera> {};

    view.live.onUpdate = [&](const LiveModelUpdate& update)
    {
        auto at = epochMilliseconds();
        view.modelUpdated(update);
        ++updates;

        auto kept = update.reloaded && cameraBefore
                    && sameCamera(view.camera, *cameraBefore);

        if (update.reloaded && !kept)
            camerasKept = false;

        Console::print(Strings::format(
            "Viewer --check-live-link: update {} {} at {:.1f} camera kept={}",
            updates,
            update.reloaded ? "reloaded" : "showing",
            at,
            kept));

        if (!cameraBefore)
        {
            view.camera.orbit(60.f, -25.f);
            view.camera.dolly(0.8f);
            cameraBefore = view.camera;
        }
    };

    Console::print(Strings::format(
        "Viewer --check-live-link: ready, expecting {} reloads", reloads));

    auto finished = Threads::runEventLoopUntil(
        [&] { return view.reloadCount >= reloads || view.errorCount > 0; }, timeout);

    auto image = view.renderToImage(1.f);
    auto coverage = image.isValid()
                        ? litFraction(image, displayedBackground(view.options))
                        : 0.f;

    auto passed = finished && view.reloadCount == reloads && view.errorCount == 0
                  && camerasKept && coverage >= minimumLitFraction;

    Console::print(Strings::format(
        "Viewer --check-live-link: {} updates, {} reloads, {} failed imports, "
        "camera kept={} lit={:.1f}% [{}]",
        updates,
        view.reloadCount,
        view.errorCount,
        camerasKept,
        coverage * 100.f,
        passed ? "PASS" : "FAIL"));

    return passed ? 0 : 1;
}
} // namespace ViewerDemo

int main(int argc, char** argv)
{
    auto checkOnly = false;
    auto checkReload = false;
    auto liveLink = false;
    auto checkLiveLinkReloads = 0;
    auto shadows = false;
    auto watch = eacp::FilePath {};
    auto blender = eacp::FilePath {};
    auto paths = eacp::Vector<eacp::FilePath> {};

    auto cli = eacp::Args::Parser {"Viewer", "Interactive glTF 2.0 model viewer."};
    cli.flag("--check", checkOnly, "render headlessly and verify output, no window");
    cli.flag("--check-reload",
             checkReload,
             "headless hot-reload check: overwrite a copy of the first model "
             "with the second");
    cli.flag("--live-link",
             liveLink,
             "watch the eacp_live_link add-on's default export folder");
    cli.option("--check-live-link",
               checkLiveLinkReloads,
               "headless live-link check: watch the live-link (or --watch) "
               "folder until this many exports have reloaded in place");
    cli.option("--watch", watch, "a folder (or model file) to watch and reload");
    cli.flag("--shadows", shadows, "start with shadows on (S toggles them)");
    cli.option("--blender",
               blender,
               "the Blender executable for opening .blend files "
               "(default: BLENDER_SUPPORT_BLENDER, PATH, standard installs)");
    cli.positional(
        paths,
        "files",
        "optional .glb, .gltf, .obj or .blend model and .hdr environment");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    if (checkReload)
    {
        if (paths.size() != 2)
        {
            eacp::Console::print("Viewer --check-reload needs two model files");
            return 1;
        }

        return ViewerDemo::runCheckReload(paths[0], paths[1]);
    }

    auto files = ViewerDemo::sortFiles(paths);
    files.blender = blender;
    files.shadows = shadows;

    if (liveLink)
        files.watch = BlenderSupport::defaultLiveLinkFolder();
    else if (!watch.empty())
        files.watch = watch;

    if (checkLiveLinkReloads > 0)
        return ViewerDemo::runCheckLiveLink(
            files.watch.value_or(BlenderSupport::defaultLiveLinkFolder()),
            checkLiveLinkReloads);

    if (checkOnly)
        return ViewerDemo::runCheck(files);

    auto options = eacp::Graphics::WindowOptions {.title = "Blender Model Viewer",
                                                  .width = 1024,
                                                  .height = 720,
                                                  .minWidth = 480,
                                                  .minHeight = 320};

    return eacp::Graphics::runWindowedApp<ViewerDemo::ViewerView>(options, files);
}
