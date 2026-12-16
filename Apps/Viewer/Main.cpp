#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <eacp/Core/App/App.h>
#include <eacp/Core/App/Args.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/GPU/GPU.h>
#include <eacp/Graphics/Graphics.h>

#include <algorithm>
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
    return {"glb", "gltf", "hdr", "bin", "png", "jpg", "jpeg"};
}

struct ViewerFiles
{
    std::optional<FilePath> model;
    std::optional<FilePath> environment;

    bool empty() const { return !model && !environment; }
};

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
    {
        setSampleCount(1);
        options.sampleCount = samples;
        setHandlesMouseEvents(true);
        setGrabsFocusOnMouseDown(true);
        setAcceptsFileDrops(true);

        if (!initialFiles.model || !loadModelFile(*initialFiles.model))
            loadModel(makeFallbackCube());

        if (initialFiles.environment)
            loadEnvironmentFile(*initialFiles.environment);
    }

    void loadModel(const Model& modelToShow)
    {
        model = modelToShow;
        gpuModel = GpuModel::upload(model);
        player.emplace(model);
        playClip(0);
        camera.frame(gpuModel.bounds);
        setContinuous(!model.animations.empty());
        repaint();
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
            loadModelFile(*files.model);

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

    bool loadModelFile(const FilePath& path)
    {
        auto result = importGltf(path);

        if (!result.model)
        {
            Console::print(Strings::format(
                "Viewer: failed to load {}: {}", path.str(), result.error));
            return false;
        }

        loadModel(*result.model);

        if (auto* window = getWindow())
            window->setTitle(
                Strings::format("Blender Model Viewer - {}", path.fileName()));

        return true;
    }

    void openFilePicker()
    {
        auto pickerOptions = Apps::FilePickerOptions {};
        pickerOptions.allowedExtensions = pickableExtensions();
        pickerOptions.title = "Open glTF Model or HDR Environment";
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
} // namespace ViewerDemo

int main(int argc, char** argv)
{
    auto checkOnly = false;
    auto paths = eacp::Vector<eacp::FilePath> {};

    auto cli = eacp::Args::Parser {"Viewer", "Interactive glTF 2.0 model viewer."};
    cli.flag("--check", checkOnly, "render headlessly and verify output, no window");
    cli.positional(
        paths, "files", "optional .glb or .gltf model and .hdr environment to open");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    auto files = ViewerDemo::sortFiles(paths);

    if (checkOnly)
        return ViewerDemo::runCheck(files);

    auto options = eacp::Graphics::WindowOptions {.title = "Blender Model Viewer",
                                                  .width = 1024,
                                                  .height = 720,
                                                  .minWidth = 480,
                                                  .minHeight = 320};

    return eacp::Graphics::runWindowedApp<ViewerDemo::ViewerView>(options, files);
}
