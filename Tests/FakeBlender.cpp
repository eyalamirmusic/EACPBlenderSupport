#include <eacp/Core/Utils/Console.h>
#include <eacp/Core/Utils/Files.h>

#include <optional>
#include <string>

// Stands in for Blender in the tests. It checks that it was started the way
// blendExportCommand starts Blender, then "exports" by copying the .blend,
// which in the tests is a .glb renamed, to the output. A .blend named
// fail*.blend fails the way a Python error in the export does.
namespace FakeBlender
{
using eacp::FilePath;
using eacp::Vector;
namespace Files = eacp::Files;

struct Command
{
    FilePath blend;
    FilePath script;
    FilePath output;
};

std::optional<Command> parse(const Vector<std::string>& args)
{
    auto shape = args.size() >= 9 && args[0] == "-b"
                 && args[1] == "--factory-startup" && args[3] == "--python-exit-code"
                 && args[4] == "1" && args[5] == "--python" && args[7] == "--";

    if (!shape)
        return std::nullopt;

    return Command {args[2], args[6], args[8]};
}

int run(const Vector<std::string>& args)
{
    auto command = parse(args);

    if (!command)
    {
        eacp::Console::printError("FakeBlender: not called the way Blender is");
        return 2;
    }

    if (Files::readFile(command->script).find("export_scene.gltf")
        == std::string::npos)
    {
        eacp::Console::printError("FakeBlender: the script does not export glTF");
        return 3;
    }

    if (command->blend.fileName().starts_with("fail"))
    {
        eacp::Console::print("Error: Python: the scene could not be exported");
        return 1;
    }

    return Files::copyFile(command->blend, command->output) ? 0 : 4;
}
} // namespace FakeBlender

int main(int argc, char** argv)
{
    auto args = eacp::Vector<std::string> {};

    for (int i = 1; i < argc; ++i)
        args.add(argv[i]);

    return FakeBlender::run(args);
}
