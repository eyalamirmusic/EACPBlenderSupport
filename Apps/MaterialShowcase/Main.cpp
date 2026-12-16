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
#include <optional>
#include <string>

namespace MaterialShowcaseDemo
{
using namespace eacp;
using namespace BlenderSupport;
using namespace BlenderSupport::Render;

namespace
{
struct EnvironmentSource
{
    std::string name;
    HdrImage image;
};

Vector<EnvironmentSource> builtInEnvironments()
{
    auto sources = Vector<EnvironmentSource> {};
    sources.add(EnvironmentSource {"Studio", makeNeutralEnvironment()});
    sources.add(EnvironmentSource {"White furnace",
                                   HdrImage::filled(64, 32, {1.f, 1.f, 1.f})});
    return sources;
}

// A .gltf's buffers and images are picked with it, since a page reads only the
// files it is handed, each pick copied into a folder of its own.
Vector<std::string> pickableExtensions()
{
    return {"hdr", "glb", "gltf", "bin", "png", "jpg", "jpeg"};
}

struct ShowcaseFiles
{
    std::optional<FilePath> model;
    Vector<FilePath> environments;
};

ShowcaseFiles sortFiles(const Vector<FilePath>& files)
{
    auto sorted = ShowcaseFiles {};

    for (const auto& path: files)
    {
        if (path.hasExtension("hdr"))
            sorted.environments.add(path);
        else if (!sorted.model && formatFromPath(path) != ModelFormat::Unknown)
            sorted.model = path;
    }

    return sorted;
}

ShowcaseFiles sortFiles(const Vector<std::string>& files)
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

float colourDistance(const Graphics::Color& a, const Graphics::Color& b)
{
    return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
}
} // namespace

struct ShowcaseView final : GPU::GPUView
{
    explicit ShowcaseView(const ShowcaseFiles& files = {}, int samples = 4)
        : environments(builtInEnvironments())
    {
        setSampleCount(1);
        options.sampleCount = samples;
        options.showSky = true;
        setHandlesMouseEvents(true);
        setGrabsFocusOnMouseDown(true);
        setAcceptsFileDrops(true);

        auto builtInCount = environments.size();

        for (const auto& path: files.environments)
            addEnvironmentFile(path);

        selectEnvironment(environments.size() > builtInCount ? builtInCount : 0);

        if (!files.model || !loadModelFile(*files.model))
            showGrid();
    }

    void showGrid()
    {
        showModel(makeMaterialGrid(gridSettings), "metallic x roughness grid");
        camera.yaw = 0.f;
        camera.pitch = 0.f;
    }

    void showModel(const Model& model, const std::string& title)
    {
        gpuModel = GpuModel::upload(model);
        camera.frame(gpuModel.bounds);
        modelTitle = title;
        updateTitle();
        repaint();
    }

    bool loadModelFile(const FilePath& path)
    {
        auto result = importModel(path);

        if (!result.model)
        {
            Console::print(Strings::format("MaterialShowcase: failed to load {}: {}",
                                           path.str(),
                                           result.error));
            return false;
        }

        showModel(*result.model, path.fileName());
        return true;
    }

    bool addEnvironmentFile(const FilePath& path)
    {
        auto image = loadHdr(path);

        if (!image)
        {
            Console::print(Strings::format(
                "MaterialShowcase: failed to load environment {}", path.str()));
            return false;
        }

        environments.add(EnvironmentSource {path.fileName(), std::move(*image)});
        return true;
    }

    void selectEnvironment(int index)
    {
        if (environments.empty())
            return;

        environmentIndex = (index % environments.size() + environments.size())
                           % environments.size();
        const auto& source = environments[environmentIndex];
        renderer.setEnvironment(EnvironmentLighting::fromHdr(source.image));
        Console::print(
            Strings::format("MaterialShowcase: environment {}", source.name));
        updateTitle();
        repaint();
    }

    void updateTitle()
    {
        if (auto* window = getWindow())
            window->setTitle(Strings::format("Material Showcase - {} - {}",
                                             modelTitle,
                                             environments[environmentIndex].name));
    }

    void loadFiles(const ShowcaseFiles& files)
    {
        if (files.model)
            loadModelFile(*files.model);

        auto added = false;

        for (const auto& path: files.environments)
            added = addEnvironmentFile(path) || added;

        if (added)
            selectEnvironment(environments.size() - 1);
    }

    void openFilePicker()
    {
        auto pickerOptions = Apps::FilePickerOptions {};
        pickerOptions.allowedExtensions = pickableExtensions();
        pickerOptions.title = "Open HDR Environments or a glTF Model";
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
        if (event.keyCode == Graphics::KeyCode::E)
            selectEnvironment(environmentIndex + 1);
        else if (event.keyCode == Graphics::KeyCode::G)
            showGrid();
        else if (event.keyCode == Graphics::KeyCode::R)
            reframe();
        else if (event.keyCode == Graphics::KeyCode::B)
            toggleSky();
        else if (event.keyCode == Graphics::KeyCode::I)
            toggleEnvironmentLight();
        else if (event.keyCode == Graphics::KeyCode::O)
            openFilePicker();
        else if (event.keyCode == Graphics::KeyCode::T)
            nextTonemapperChoice();
        else if (event.keyCode == Graphics::KeyCode::Equals)
            changeExposure(0.5f);
        else if (event.keyCode == Graphics::KeyCode::Minus)
            changeExposure(-0.5f);
        else
            passKeyOn();
    }

    bool fileDragEnter(const Vector<std::string>& files, Graphics::Point) override
    {
        return acceptsAny(files);
    }

    bool fileDragMove(const Vector<std::string>& files, Graphics::Point) override
    {
        return acceptsAny(files);
    }

    void filesDropped(const Vector<std::string>& files, Graphics::Point) override
    {
        loadFiles(sortFiles(files));
    }

    static bool acceptsAny(const Vector<std::string>& files)
    {
        auto sorted = sortFiles(files);
        return sorted.model || !sorted.environments.empty();
    }

    void reframe()
    {
        camera.frame(gpuModel.bounds);
        repaint();
    }

    void toggleSky()
    {
        options.showSky = !options.showSky;
        repaint();
    }

    void toggleEnvironmentLight()
    {
        options.environmentIntensity =
            options.environmentIntensity > 0.f ? 0.f : 1.f;
        Console::print(
            Strings::format("MaterialShowcase: environment light {}",
                            options.environmentIntensity > 0.f ? "on" : "off"));
        repaint();
    }

    void nextTonemapperChoice()
    {
        options.tonemapper = nextTonemapper(options.tonemapper);
        Console::print(Strings::format("MaterialShowcase: tonemapper {}",
                                       tonemapperName(options.tonemapper)));
        repaint();
    }

    void changeExposure(float stops)
    {
        options.exposure =
            std::clamp(options.exposure * std::exp2(stops), 1.f / 256.f, 256.f);
        Console::print(
            Strings::format("MaterialShowcase: exposure {:.3f}", options.exposure));
        repaint();
    }

    void render(GPU::Frame& frame) override
    {
        renderer.render(frame, gpuModel, camera, options);
    }

    MaterialGridSettings gridSettings;
    Vector<EnvironmentSource> environments;
    int environmentIndex = 0;
    std::string modelTitle;
    GpuModel gpuModel;
    OrbitCamera camera;
    RenderOptions options;
    Renderer renderer;
};

Graphics::WindowOptions showcaseWindowOptions()
{
    return {.title = "Material Showcase",
            .width = 1100,
            .height = 800,
            .minWidth = 480,
            .minHeight = 320};
}

// The view has no window while it is built, so the title naming its model and
// environment is set once the window holds it.
struct ShowcaseApp
{
    explicit ShowcaseApp(const ShowcaseFiles& files)
        : shown(showcaseWindowOptions(), files)
    {
        shown.view.updateTitle();
    }

    Graphics::ViewWindow<ShowcaseView> shown;
};

Graphics::Color sphereCentrePixel(const Graphics::Image& image,
                                  const ShowcaseView& view,
                                  const Vec3& centre)
{
    auto width = static_cast<float>(image.width());
    auto height = static_cast<float>(image.height());
    auto clip =
        transformPoint(view.camera.viewProjectionMatrix(width / height), centre);
    auto x = static_cast<int>((clip.x * 0.5f + 0.5f) * width);
    auto y = static_cast<int>((0.5f - clip.y * 0.5f) * height);
    return image.at(x, y);
}

// Passes when the corner shows the background, every sphere's centre is lit,
// and the sweep changes the shading: rough metal differs from rough plastic
// and the mirror metal differs from the rough one.
int runCheck(const ShowcaseFiles& files)
{
    if (!GPU::Device::shared().isValid())
    {
        Console::print("MaterialShowcase --check: no GPU device");
        return 1;
    }

    auto environmentsOnly = ShowcaseFiles {};
    environmentsOnly.environments = files.environments;

    auto view = ShowcaseView {environmentsOnly, 4};
    view.options.showSky = false;
    view.setBounds({0.f, 0.f, 320.f, 240.f});

    auto image = view.renderToImage(1.f);

    if (!image.isValid())
    {
        Console::print(
            "MaterialShowcase --check: renderToImage returned an invalid image");
        return 1;
    }

    auto background = displayedBackground(view.options);
    auto grid = makeMaterialGrid(view.gridSettings);
    auto litSpheres = 0;

    for (const auto& node: grid.nodes)
        if (!isNearColor(sphereCentrePixel(image, view, node.local.translation),
                         background,
                         0.03f))
            ++litSpheres;

    auto columns = view.gridSettings.roughnessSteps;
    auto last = grid.nodes.size() - 1;
    auto at = [&](int index)
    { return sphereCentrePixel(image, view, grid.nodes[index].local.translation); };

    auto metalVersusPlastic = colourDistance(at(columns - 1), at(last));
    auto shinyVersusRough = colourDistance(at(last - columns + 1), at(last));
    auto cornerClear = isNearColor(image.at(2, 2), background, 0.03f);
    auto passed = cornerClear && litSpheres == grid.nodes.size()
                  && metalVersusPlastic > 0.05f && shinyVersusRough > 0.02f;

    Console::print(Strings::format(
        "MaterialShowcase --check: {}x{} lit spheres {}/{} metal-vs-plastic {:.3f} "
        "shiny-vs-rough {:.3f} corner {} [{}]",
        image.width(),
        image.height(),
        litSpheres,
        grid.nodes.size(),
        metalVersusPlastic,
        shinyVersusRough,
        cornerClear ? "clear" : "covered",
        passed ? "PASS" : "FAIL"));

    return passed ? 0 : 1;
}
} // namespace MaterialShowcaseDemo

int main(int argc, char** argv)
{
    auto checkOnly = false;
    auto paths = eacp::Vector<eacp::FilePath> {};

    auto cli = eacp::Args::Parser {"MaterialShowcase",
                                   "PBR spheres sweeping metallic and roughness."};
    cli.flag("--check", checkOnly, "render headlessly and verify output, no window");
    cli.positional(paths,
                   "files",
                   "optional .hdr environments and a .glb or .gltf model to show "
                   "instead of the sphere grid");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    auto files = MaterialShowcaseDemo::sortFiles(paths);

    if (checkOnly)
        return MaterialShowcaseDemo::runCheck(files);

    return eacp::Apps::run<MaterialShowcaseDemo::ShowcaseApp>(files);
}
