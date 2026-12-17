#include "ExtensionGallery.h"

#include <BlenderSupport/BlenderSupport.h>
#include <BlenderSupportRender/BlenderSupportRender.h>

#include <eacp/Core/App/App.h>
#include <eacp/Core/App/Args.h>
#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>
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

struct ShowcaseInputs
{
    Vector<FilePath> models;
    Vector<FilePath> environments;
    bool startWithExtensions = false;
};

ShowcaseInputs sortFiles(const Vector<FilePath>& files)
{
    auto sorted = ShowcaseInputs {};

    for (const auto& path: files)
    {
        if (path.hasExtension("hdr"))
            sorted.environments.add(path);
        else if (formatFromPath(path) != ModelFormat::Unknown)
            sorted.models.add(path);
    }

    return sorted;
}

ShowcaseInputs sortFiles(const Vector<std::string>& files)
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

float luminance(const Graphics::Color& colour)
{
    return 0.2126f * colour.r + 0.7152f * colour.g + 0.0722f * colour.b;
}

int wrapIndex(int index, int count)
{
    return (index % count + count) % count;
}

void printGalleryLegend()
{
    Console::print("MaterialShowcase: KHR_materials_* gallery, left to right, "
                   "each sweeping from bottom to top:");

    for (int index = 0; index < galleryColumnCount; ++index)
    {
        auto column = galleryColumn(index);
        Console::print(Strings::format(
            "  {:<32} {}", extensionName(column), sweepDescription(column)));
    }
}
} // namespace

// The scenes N steps through: the metallic x roughness grid, the
// KHR_materials_* gallery, then each model opened, picked or dropped.
constexpr auto gridScene = 0;
constexpr auto extensionScene = 1;
constexpr auto firstModelScene = 2;

struct ShowcaseView final : GPU::GPUView
{
    explicit ShowcaseView(const ShowcaseInputs& inputs = {}, int samples = 4)
        : environments(builtInEnvironments())
        , models(inputs.models)
    {
        setSampleCount(1);
        options.sampleCount = samples;
        options.showSky = true;
        setHandlesMouseEvents(true);
        setGrabsFocusOnMouseDown(true);
        setAcceptsFileDrops(true);

        auto builtInCount = environments.size();

        for (const auto& path: inputs.environments)
            addEnvironmentFile(path);

        selectEnvironment(environments.size() > builtInCount ? builtInCount : 0);

        if (!models.empty())
            showScene(firstModelScene);
        else
            showScene(inputs.startWithExtensions ? extensionScene : gridScene);
    }

    int sceneCount() const { return firstModelScene + models.size(); }

    void showScene(int index)
    {
        sceneIndex = wrapIndex(index, sceneCount());

        if (sceneIndex == gridScene)
            showModel(makeMaterialGrid(gridSettings), "metallic x roughness grid");
        else if (sceneIndex == extensionScene)
            showExtensionGallery();
        else
            showModelScene(sceneIndex - firstModelScene);
    }

    void showExtensionGallery()
    {
        showModel(makeExtensionGallery(gallerySettings), "KHR_materials_* gallery");
        printGalleryLegend();
    }

    bool showsSphereSweep() const { return sceneIndex < firstModelScene; }

    // A sweep is a flat panel, seen square on and closer than the bounding
    // sphere framing, which leaves room to orbit a model.
    void frameCamera()
    {
        camera.frame(gpuModel.bounds);

        if (showsSphereSweep())
        {
            camera.yaw = 0.f;
            camera.pitch = 0.f;
            camera.distance *= 0.6f;
        }
    }

    // A model that no longer loads leaves the list.
    void showModelScene(int modelIndex)
    {
        if (loadModelFile(models[modelIndex]))
            return;

        models.erase(models.begin() + modelIndex);
        showScene(gridScene);
    }

    void showModel(const Model& model, const std::string& title)
    {
        gpuModel = GpuModel::upload(model);
        frameCamera();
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

        environmentIndex = wrapIndex(index, environments.size());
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

    void loadFiles(const ShowcaseInputs& inputs)
    {
        if (!inputs.models.empty())
        {
            auto firstNew = models.size();
            models.addFrom(inputs.models);
            showScene(firstModelScene + firstNew);
        }

        auto added = false;

        for (const auto& path: inputs.environments)
            added = addEnvironmentFile(path) || added;

        if (added)
            selectEnvironment(environments.size() - 1);
    }

    void openFilePicker()
    {
        auto pickerOptions = Apps::FilePickerOptions {};
        pickerOptions.allowedExtensions = pickableExtensions();
        pickerOptions.title = "Open HDR Environments or glTF Models";
        pickerOptions.allowMultiple = true;

        Apps::chooseFilesAsync(pickerOptions,
                               [this](const Vector<std::string>& chosen)
                               { loadFiles(sortFiles(chosen)); });
    }

    void mouseDown(const Graphics::MouseEvent& event) override
    {
        if (event.button == Graphics::MouseButton::Left && event.clickCount >= 2)
            reframe();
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
            showScene(gridScene);
        else if (event.keyCode == Graphics::KeyCode::X)
            showScene(extensionScene);
        else if (event.keyCode == Graphics::KeyCode::N)
            showScene(sceneIndex + 1);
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
        return !sorted.models.empty() || !sorted.environments.empty();
    }

    void reframe()
    {
        frameCamera();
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
    ExtensionGallerySettings gallerySettings;
    Vector<EnvironmentSource> environments;
    int environmentIndex = 0;
    Vector<FilePath> models;
    int sceneIndex = gridScene;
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
    explicit ShowcaseApp(const ShowcaseInputs& inputs)
        : shown(showcaseWindowOptions(), inputs)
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

struct SphereSweepImage
{
    Graphics::Image image;
    Graphics::Color background;
    int litSpheres = 0;
    bool cornerClear = false;
};

// The view's scene drawn headlessly at 640x480 without the sky, and how many
// of the model's sphere centres show something other than the background.
SphereSweepImage renderSphereSweep(ShowcaseView& view,
                                   const Model& model,
                                   const std::optional<FilePath>& saveDirectory,
                                   const std::string& label)
{
    view.options.showSky = false;
    view.setBounds({0.f, 0.f, 640.f, 480.f});

    auto result = SphereSweepImage {};
    result.image = view.renderToImage(1.f);

    if (!result.image.isValid())
        return result;

    if (saveDirectory)
    {
        Files::createDirectories(*saveDirectory);
        result.image.save(*saveDirectory
                          / Strings::format("MaterialShowcase-{}.png", label));
    }

    result.background = displayedBackground(view.options);
    result.cornerClear =
        isNearColor(result.image.at(2, 2), result.background, 0.03f);

    for (const auto& node: model.nodes)
        if (!isNearColor(
                sphereCentrePixel(result.image, view, node.local.translation),
                result.background,
                0.03f))
            ++result.litSpheres;

    return result;
}

// Passes when the corner shows the background, every sphere's centre is lit,
// and the sweep changes the shading: rough metal differs from rough plastic
// and the mirror metal differs from the rough one.
bool checkGrid(const ShowcaseInputs& inputs,
               const std::optional<FilePath>& saveDirectory)
{
    auto view = ShowcaseView {inputs, 4};
    auto grid = makeMaterialGrid(view.gridSettings);
    auto sweep = renderSphereSweep(view, grid, saveDirectory, "grid");

    if (!sweep.image.isValid())
    {
        Console::print(
            "MaterialShowcase --check: renderToImage returned an invalid image");
        return false;
    }

    auto columns = view.gridSettings.roughnessSteps;
    auto last = grid.nodes.size() - 1;
    auto at = [&](int index)
    {
        return sphereCentrePixel(
            sweep.image, view, grid.nodes[index].local.translation);
    };

    auto metalVersusPlastic = colourDistance(at(columns - 1), at(last));
    auto shinyVersusRough = colourDistance(at(last - columns + 1), at(last));
    auto passed = sweep.cornerClear && sweep.litSpheres == grid.nodes.size()
                  && metalVersusPlastic > 0.05f && shinyVersusRough > 0.02f;

    Console::print(Strings::format(
        "MaterialShowcase --check grid: {}x{} lit spheres {}/{} metal-vs-plastic "
        "{:.3f} shiny-vs-rough {:.3f} corner {} [{}]",
        sweep.image.width(),
        sweep.image.height(),
        sweep.litSpheres,
        grid.nodes.size(),
        metalVersusPlastic,
        shinyVersusRough,
        sweep.cornerClear ? "clear" : "covered",
        passed ? "PASS" : "FAIL"));

    return passed;
}

// Passes when every sphere's centre is lit, each extension's sweep changes the
// shading from bottom to top, the emission brightens and the volume reddens.
bool checkExtensionGallery(const ShowcaseInputs& inputs,
                           const std::optional<FilePath>& saveDirectory)
{
    auto galleryInputs = inputs;
    galleryInputs.startWithExtensions = true;

    auto view = ShowcaseView {galleryInputs, 4};
    auto gallery = makeExtensionGallery(view.gallerySettings);
    auto sweep = renderSphereSweep(view, gallery, saveDirectory, "extensions");

    if (!sweep.image.isValid())
    {
        Console::print(
            "MaterialShowcase --check: renderToImage returned an invalid image");
        return false;
    }

    auto top = (view.gallerySettings.steps - 1) * galleryColumnCount;
    auto at = [&](int index)
    {
        return sphereCentrePixel(
            sweep.image, view, gallery.nodes[index].local.translation);
    };

    auto passed = sweep.cornerClear && sweep.litSpheres == gallery.nodes.size();

    Console::print(Strings::format(
        "MaterialShowcase --check extensions: {}x{} lit spheres {}/{} corner {} [{}]",
        sweep.image.width(),
        sweep.image.height(),
        sweep.litSpheres,
        gallery.nodes.size(),
        sweep.cornerClear ? "clear" : "covered",
        passed ? "PASS" : "FAIL"));

    for (int index = 0; index < galleryColumnCount; ++index)
    {
        auto bottom = at(index);
        auto topColour = at(top + index);
        auto change = colourDistance(bottom, topColour);
        auto columnPassed = change > 0.03f;
        auto detail = std::string {};

        if (galleryColumn(index) == GalleryColumn::EmissiveStrength)
        {
            columnPassed =
                columnPassed && luminance(topColour) > luminance(bottom) + 0.1f;
            detail = Strings::format(" luminance {:.3f} -> {:.3f}",
                                     luminance(bottom),
                                     luminance(topColour));
        }
        else if (galleryColumn(index) == GalleryColumn::Volume)
        {
            auto redness = [](const Graphics::Color& colour)
            { return colour.r - colour.b; };
            columnPassed =
                columnPassed && redness(topColour) > redness(bottom) + 0.05f;
            detail = Strings::format(
                " r-b {:.3f} -> {:.3f}", redness(bottom), redness(topColour));
        }

        passed = passed && columnPassed;
        Console::print(Strings::format("  {:<32} bottom-vs-top {:.3f}{} [{}]",
                                       extensionName(galleryColumn(index)),
                                       change,
                                       detail,
                                       columnPassed ? "PASS" : "FAIL"));
    }

    return passed;
}

int runCheck(const ShowcaseInputs& inputs,
             const std::optional<FilePath>& saveDirectory)
{
    if (!GPU::Device::shared().isValid())
    {
        Console::print("MaterialShowcase --check: no GPU device");
        return 1;
    }

    auto environmentsOnly = ShowcaseInputs {};
    environmentsOnly.environments = inputs.environments;

    auto gridPassed = checkGrid(environmentsOnly, saveDirectory);
    auto galleryPassed = checkExtensionGallery(environmentsOnly, saveDirectory);
    auto passed = gridPassed && galleryPassed;

    Console::print(
        Strings::format("MaterialShowcase --check [{}]", passed ? "PASS" : "FAIL"));
    return passed ? 0 : 1;
}
} // namespace MaterialShowcaseDemo

int main(int argc, char** argv)
{
    auto checkOnly = false;
    auto startWithExtensions = false;
    auto saveDirectory = std::optional<eacp::FilePath> {};
    auto paths = eacp::Vector<eacp::FilePath> {};

    auto cli = eacp::Args::Parser {
        "MaterialShowcase",
        "PBR spheres sweeping metallic and roughness, and the KHR_materials_* "
        "extensions."};
    cli.flag("--check", checkOnly, "render headlessly and verify output, no window");
    cli.flag("--extensions",
             startWithExtensions,
             "start on the KHR_materials_* gallery rather than the grid");
    cli.option("--save-frames",
               saveDirectory,
               "with --check, write the rendered frames as PNGs here");
    cli.positional(paths,
                   "files",
                   "optional .hdr environments and .glb or .gltf models, shown "
                   "instead of the sphere grid; N steps through them");

    if (auto code = cli.exitCodeFor(cli.parse(argc, argv)))
        return *code;

    auto inputs = MaterialShowcaseDemo::sortFiles(paths);
    inputs.startWithExtensions = startWithExtensions;

    if (checkOnly)
        return MaterialShowcaseDemo::runCheck(inputs, saveDirectory);

    return eacp::Apps::run<MaterialShowcaseDemo::ShowcaseApp>(inputs);
}
