#pragma once

#include "../Blender/BlendImport.h"

#include <eacp/Core/Utils/FileWatcher.h>
#include <eacp/Core/Utils/Time.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace BlenderSupport
{
// The folder the eacp_live_link Blender add-on exports to by default:
// <temp>/eacp_live_link, the same path Python's tempfile.gettempdir() gives.
FilePath defaultLiveLinkFolder();

struct LiveModelOptions
{
    eacp::Time::MS pollInterval {100};

    // A burst of writes (an exporter writing a .glb in chunks, a rename over
    // the old file) is one reload once it has been quiet this long.
    eacp::Time::MS settle {150};

    BlendImportOptions blend;
};

struct LiveModelUpdate
{
    const Model& model;
    const FilePath& path;

    // The file shown before was loaded again, so the view keeps its camera.
    bool reloaded = false;
};

// A model file kept in step with the disk. open() a model file to show it and
// reload it whenever it changes, or a folder to show whichever model was
// written there last (the live-link folder). A file that fails to import, as
// one caught mid-write does, leaves the shown model in place and reports an
// error; the write that completes it triggers the next reload. A .blend is
// exported through Blender off the main thread.
//
// Watching is a poll on the main thread, so updates and errors arrive there,
// and only while the event loop runs. The callbacks must not destroy the
// LiveModel or call open() or close().
class LiveModel
{
public:
    using UpdateFunc = std::function<void(const LiveModelUpdate&)>;
    using ErrorFunc = std::function<void(const std::string&)>;

    explicit LiveModel(const LiveModelOptions& optionsToUse = {});
    ~LiveModel();

    LiveModel(const LiveModel&) = delete;
    LiveModel& operator=(const LiveModel&) = delete;

    // Starts watching, and loads the file, or the newest model in the folder,
    // before returning (a .blend later). A folder that is missing is created.
    void open(const FilePath& fileOrFolder);
    void close();

    bool isWatching() const;
    bool isConverting() const;
    const FilePath& getWatchedPath() const;

    // Empty until a model has loaded.
    const FilePath& getShownPath() const;

    UpdateFunc onUpdate = [](const LiveModelUpdate&) {};
    ErrorFunc onError = [](const std::string&) {};

private:
    void startWatching();
    void filesChanged(const Vector<FilePath>& changed);
    std::optional<FilePath>
        changedModelInFolder(const Vector<FilePath>& changed) const;
    bool affectsShownFile(const Vector<FilePath>& changed) const;

    void load(const FilePath& path);
    void convert(const FilePath& path);
    void finishLoad(const FilePath& path, const ImportResult& result);

    LiveModelOptions options;
    FilePath watchedPath;
    FilePath shownPath;
    bool watchingFolder = false;
    bool converting = false;
    std::optional<FilePath> pendingLoad;
    OwningPointer<eacp::Files::FileWatcher> watcher;
    std::shared_ptr<LiveModel*> lifetime;
};
} // namespace BlenderSupport
