#include "BlendImport.h"

#include <BlenderSupportGenerated/ExportScript.h>

#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/Format.h>
#include <eacp/Core/Utils/Strings.h>
#include <eacp/Core/Utils/TemporaryFile.h>

#include <memory>
#include <variant>

namespace BlenderSupport
{
namespace Files = eacp::Files;
namespace Processes = eacp::Processes;
namespace Strings = eacp::Strings;
namespace Threads = eacp::Threads;

namespace
{
constexpr std::size_t reportedOutputLength = 2000;

std::string outputTail(const std::string& output)
{
    auto text = Strings::trim(output);

    if (text.size() <= reportedOutputLength)
        return text;

    return "..." + text.substr(text.size() - reportedOutputLength);
}

ImportResult blendFailure(std::string message)
{
    auto result = ImportResult {};
    result.error = std::move(message);
    return result;
}

// A temporary folder holding the export script and Blender's .glb, removed
// with the job once the model has been imported from it.
struct BlendExportJob
{
    BlendExportJob(const FilePath& blenderToUse,
                   const FilePath& blendToExport,
                   const BlendImportOptions& options)
        : blender(blenderToUse)
        , blend(blendToExport)
        , script(folder.path() / "export_gltf.py")
        , output(folder.path() / (blend.stem() + ".glb"))
        , command(blendExportCommand(blender,
                                     blend,
                                     script,
                                     output,
                                     options.selectedOnly,
                                     options.exportSettings))
        , meshes(options.meshes)
    {
    }

    bool prepare()
    {
        if (!Files::createDirectories(folder.path()))
            return false;

        Files::writeFile(script, exportScriptSource());
        return Files::isFile(script);
    }

    ImportResult finish(const Processes::ProcessResult& run) const
    {
        if (!run.launched)
            return blendFailure(
                Strings::format("Could not start Blender at {}", blender.str()));

        if (!run.exited || run.exitCode != 0)
            return blendFailure(
                Strings::format("Blender failed to export {} (exit {}): {}",
                                blend.fileName(),
                                run.exitCode,
                                outputTail(run.output)));

        if (!Files::isFile(output))
            return blendFailure(Strings::format("Blender wrote no model for {}: {}",
                                                blend.fileName(),
                                                outputTail(run.output)));

        auto imported = importGltf(output, meshes);

        if (!imported.model)
            imported.error = Strings::format(
                "Blender's export of {}: {}", blend.fileName(), imported.error);

        return imported;
    }

    eacp::TemporaryFile folder;
    FilePath blender;
    FilePath blend;
    FilePath script;
    FilePath output;
    Processes::ProcessOptions command;
    MeshProcessing meshes;
};

using JobOrError = std::variant<std::shared_ptr<BlendExportJob>, std::string>;

JobOrError prepareJob(const FilePath& blend, const BlendImportOptions& options)
{
    if (!Files::isFile(blend))
        return Strings::format("No such file: {}", blend.str());

    auto blender = findBlender(options.blender);

    if (!blender)
        return blenderNotFoundMessage(options.blender);

    auto job = std::make_shared<BlendExportJob>(*blender, blend, options);

    if (!job->prepare())
        return Strings::format("Could not write Blender's export script to {}",
                               job->script.str());

    return job;
}
} // namespace

std::string_view exportScriptSource()
{
    return Generated::exportScript;
}

Vector<std::string> exportScriptArguments(const BlendExportSettings& settings)
{
    auto defaults = BlendExportSettings {};
    auto arguments = Vector<std::string> {};

    if (!settings.tangents)
        arguments.add("--no-tangents");
    if (!settings.textureCoordinates)
        arguments.add("--no-uvs");
    if (!settings.vertexColours)
        arguments.add("--no-vertex-colours");
    if (settings.quantize)
        arguments.add("--quantize");
    if (settings.quantize && settings.positionBits != defaults.positionBits)
        arguments.add({"--position-bits", std::to_string(settings.positionBits)});
    if (settings.quantize && settings.normalBits != defaults.normalBits)
        arguments.add({"--normal-bits", std::to_string(settings.normalBits)});
    if (settings.meshopt)
        arguments.add("--meshopt");

    return arguments;
}

Processes::ProcessOptions blendExportCommand(const FilePath& blender,
                                             const FilePath& blend,
                                             const FilePath& script,
                                             const FilePath& output,
                                             bool selectedOnly,
                                             const BlendExportSettings& settings)
{
    auto command = Processes::ProcessOptions {};
    command.executable = blender.str();
    command.arguments = {"-b",
                         "--factory-startup",
                         blend.str(),
                         "--python-exit-code",
                         "1",
                         "--python",
                         script.str(),
                         "--",
                         output.str()};

    if (selectedOnly)
        command.arguments.add("--selected-only");

    for (auto& argument: exportScriptArguments(settings))
        command.arguments.add(argument);

    command.mergeErrorOutput = true;
    command.noWindow = true;
    command.killDescendants = true;
    return command;
}

ImportResult importBlend(const FilePath& blend, const BlendImportOptions& options)
{
    auto prepared = prepareJob(blend, options);

    if (auto* error = std::get_if<std::string>(&prepared))
        return blendFailure(*error);

    auto job = std::get<std::shared_ptr<BlendExportJob>>(prepared);
    return job->finish(Processes::run(job->command));
}

Threads::Async<ImportResult> importBlendAsync(const FilePath& blend,
                                              const BlendImportOptions& options)
{
    auto promise = Threads::AsyncPromise<ImportResult> {};
    auto prepared = prepareJob(blend, options);

    if (auto* error = std::get_if<std::string>(&prepared))
    {
        promise.resolve(blendFailure(*error));
        return promise.get();
    }

    auto job = std::get<std::shared_ptr<BlendExportJob>>(prepared);

    Processes::runAsync(job->command)
        .then([job, promise](const Processes::ProcessResult& run)
              { promise.resolve(job->finish(run)); },
              [promise](const std::string& error)
              { promise.resolve(blendFailure(error)); });

    return promise.get();
}
} // namespace BlenderSupport
