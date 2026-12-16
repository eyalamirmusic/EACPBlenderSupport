#include "LiveModel.h"
#include "../Import/ModelImporter.h"
#include "../ModelFormat.h"

#include <eacp/Core/Utils/File.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>

#include <utility>

namespace BlenderSupport
{
namespace Files = eacp::Files;
namespace Strings = eacp::Strings;

namespace
{
constexpr std::string_view modelPattern = "*.glb;*.gltf;*.obj;*.blend";

// A .gltf and an .obj read buffers, images and materials beside them, so a
// change to any file in their folder may change the model.
bool readsSidecarFiles(const FilePath& path)
{
    auto format = formatFromPath(path);
    return format == ModelFormat::GLTF || format == ModelFormat::OBJ;
}

bool isModel(const FilePath& path)
{
    return formatFromPath(path) != ModelFormat::Unknown && Files::isFile(path);
}

std::int64_t modificationTime(const FilePath& path)
{
    return eacp::File {path}.modificationTime();
}

std::optional<FilePath> newest(const Vector<FilePath>& candidates)
{
    auto found = std::optional<FilePath> {};

    for (const auto& path: candidates)
        if (isModel(path)
            && (!found || modificationTime(path) > modificationTime(*found)))
            found = path;

    return found;
}

bool isWatchedFolder(const FilePath& path)
{
    return Files::isDirectory(path)
           || (!Files::exists(path) && formatFromPath(path) == ModelFormat::Unknown);
}
} // namespace

FilePath defaultLiveLinkFolder()
{
    return FilePath::tempDirectory() / "eacp_live_link";
}

LiveModel::LiveModel(const LiveModelOptions& optionsToUse)
    : options(optionsToUse)
    , lifetime(std::make_shared<LiveModel*>(this))
{
}

LiveModel::~LiveModel() = default;

void LiveModel::open(const FilePath& fileOrFolder)
{
    close();

    watchedPath = fileOrFolder;
    watchingFolder = isWatchedFolder(fileOrFolder);

    if (watchingFolder)
        Files::createDirectories(watchedPath);

    startWatching();

    if (!watchingFolder)
    {
        load(watchedPath);
        return;
    }

    auto directoryOptions = Files::DirectoryOptions {};
    directoryOptions.pattern = std::string {modelPattern};

    if (auto latest = newest(Files::listFiles(watchedPath, directoryOptions)))
        load(*latest);
}

void LiveModel::close()
{
    watcher.reset();
    watchedPath = {};
    shownPath = {};
    watchingFolder = false;
    pendingLoad.reset();
    lifetime = std::make_shared<LiveModel*>(this);
    converting = false;
}

bool LiveModel::isWatching() const
{
    return watcher != nullptr;
}

bool LiveModel::isConverting() const
{
    return converting;
}

const FilePath& LiveModel::getWatchedPath() const
{
    return watchedPath;
}

const FilePath& LiveModel::getShownPath() const
{
    return shownPath;
}

void LiveModel::startWatching()
{
    auto watcherOptions = eacp::Files::FileWatcherOptions {};
    watcherOptions.pollInterval = options.pollInterval;
    watcherOptions.settle = options.settle;
    watcherOptions.recursive = false;

    auto watched = watchedPath;

    if (watchingFolder)
        watcherOptions.pattern = std::string {modelPattern};
    else if (readsSidecarFiles(watchedPath))
        watched = watchedPath.parentDirectory();

    watcher = makeOwned<eacp::Files::FileWatcher>(
        Vector<FilePath> {watched},
        [this](const Vector<FilePath>& changed) { filesChanged(changed); },
        watcherOptions);
}

void LiveModel::filesChanged(const Vector<FilePath>& changed)
{
    if (watchingFolder)
    {
        if (auto model = changedModelInFolder(changed))
            load(*model);
    }
    else if (affectsShownFile(changed))
    {
        load(watchedPath);
    }
}

std::optional<FilePath>
    LiveModel::changedModelInFolder(const Vector<FilePath>& changed) const
{
    return newest(changed);
}

bool LiveModel::affectsShownFile(const Vector<FilePath>& changed) const
{
    for (const auto& path: changed)
    {
        if (path.fileName() == watchedPath.fileName())
            return true;

        if (readsSidecarFiles(watchedPath)
            && formatFromPath(path) == ModelFormat::Unknown)
            return true;
    }

    return false;
}

void LiveModel::load(const FilePath& path)
{
    if (formatFromPath(path) == ModelFormat::Blend)
        convert(path);
    else
        finishLoad(path, importModel(path, options.blend));
}

// One Blender runs at a time. A save that lands while it runs is exported
// once it has finished, so the last save always wins.
void LiveModel::convert(const FilePath& path)
{
    if (converting)
    {
        pendingLoad = path;
        return;
    }

    converting = true;
    auto alive = std::weak_ptr<LiveModel*> {lifetime};

    importBlendAsync(path, options.blend)
        .then(
            [alive, path](const ImportResult& result)
            {
                auto self = alive.lock();

                if (!self)
                    return;

                auto& live = **self;
                live.converting = false;
                live.finishLoad(path, result);

                if (auto next = std::exchange(live.pendingLoad, std::nullopt))
                    live.load(*next);
            });
}

void LiveModel::finishLoad(const FilePath& path, const ImportResult& result)
{
    if (!result.model)
    {
        onError(Strings::format("{}: {}", path.fileName(), result.error));
        return;
    }

    auto reloaded = path == shownPath;
    shownPath = path;
    onUpdate({*result.model, path, reloaded});
}
} // namespace BlenderSupport
