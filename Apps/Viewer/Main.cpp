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

std::optional<FilePath> firstSupportedModel(const Vector<std::string>& files)
{
    for (const auto& entry: files)
    {
        auto path = FilePath {entry};

        if (formatFromPath(path) != ModelFormat::Unknown)
            return path;
    }

    return std::nullopt;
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
    explicit ViewerView(std::optional<FilePath> initialFile = std::nullopt,
                        int samples = 4)
    {
        setDepth(true);
        setSampleCount(samples);
        setHandlesMouseEvents(true);
        setGrabsFocusOnMouseDown(true);
        setAcceptsFileDrops(true);

        if (!initialFile || !loadFile(*initialFile))
            loadModel(makeFallbackCube());
    }

    void loadModel(const Model& model)
    {
        gpuModel = GpuModel::upload(model);
        camera.frame(gpuModel.bounds);
        repaint();
    }

    bool loadFile(const FilePath& path)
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
        pickerOptions.allowedExtensions = {"glb", "gltf"};
        pickerOptions.title = "Open glTF Model";

        Apps::chooseFileAsync(pickerOptions,
                              [this](const std::optional<std::string>& chosen)
                              {
                                  if (chosen)
                                      loadFile(FilePath {*chosen});
                              });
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
        else
        {
            passKeyOn();
        }
    }

    bool fileDragEnter(const Vector<std::string>& files, Graphics::Point) override
    {
        return firstSupportedModel(files).has_value();
    }

    bool fileDragMove(const Vector<std::string>& files, Graphics::Point) override
    {
        return firstSupportedModel(files).has_value();
    }

    void filesDropped(const Vector<std::string>& files, Graphics::Point) override
    {
        if (auto path = firstSupportedModel(files))
            loadFile(*path);
    }

    void render(GPU::Frame& frame) override
    {
        auto pass = frame.beginPass({options.clearColor});
        renderer.draw(pass,
                      gpuModel,
                      camera,
                      GPU::pixelFormatFor(frame.drawableFormat()),
                      sampleCount(),
                      options);
    }

    GpuModel gpuModel;
    OrbitCamera camera;
    RenderOptions options;
    Renderer renderer;
};

int runCheck(const std::optional<FilePath>& initialFile)
{
    if (!GPU::Device::shared().isValid())
    {
        Console::print("Viewer --check: no GPU device");
        return 1;
    }

    auto view = ViewerView {initialFile, 1};
    view.setBounds({0.f, 0.f, 256.f, 256.f});

    auto image = view.renderToImage(1.f);

    if (!image.isValid())
    {
        Console::print("Viewer --check: renderToImage returned an invalid image");
        return 1;
    }

    auto center = image.at(image.width() / 2, image.height() / 2);
    auto corner = image.at(2, 2);
    auto centerLit = !isNearColor(center, view.options.clearColor, 0.03f);
    auto cornerClear = isNearColor(corner, view.options.clearColor, 0.03f);

    Console::print(
        Strings::format("Viewer --check: {}x{} center=({:.2f},{:.2f},{:.2f}) "
                        "corner=({:.2f},{:.2f},{:.2f}) [{}]",
                        image.width(),
                        image.height(),
                        center.r,
                        center.g,
                        center.b,
                        corner.r,
                        corner.g,
                        corner.b,
                        (centerLit && cornerClear) ? "PASS" : "FAIL"));

    return (centerLit && cornerClear) ? 0 : 1;
}
} // namespace ViewerDemo

int main(int argc, char** argv)
{
    auto checkOnly = false;
    auto modelPath = std::optional<eacp::FilePath> {};

    auto cli = eacp::Args::Parser {"Viewer", "Interactive glTF 2.0 model viewer."};
    cli.flag("--check", checkOnly, "render headlessly and verify output, no window");
    cli.positional(modelPath, "model", "optional .glb or .gltf file to open");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    if (checkOnly)
        return ViewerDemo::runCheck(modelPath);

    auto options = eacp::Graphics::WindowOptions {.title = "Blender Model Viewer",
                                                  .width = 1024,
                                                  .height = 720,
                                                  .minWidth = 480,
                                                  .minHeight = 320};

    return eacp::Graphics::runWindowedApp<ViewerDemo::ViewerView>(options,
                                                                  modelPath);
}
