#include <BlenderSupport/BlenderSupport.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/TemporaryFile.h>

#include <string>

using namespace nano;
using namespace BlenderSupport;
using eacp::TemporaryFile;

namespace
{
FilePath ownAssetFile(std::string_view name)
{
    return FilePath {BLENDER_OWN_ASSET_DIRECTORY} / name;
}
} // namespace

// Tests/CMakeLists.txt bundles Assets/CheckerCube.glb into this suite.
auto tBundledWritten = test("BundledAssets/bundledFileIsWrittenOut") = []
{
    auto folder = TemporaryFile {};
    auto file = bundledAssetFile("CheckerCube.glb", folder.path());

    check(file.has_value());
    check(*file == folder.path() / "CheckerCube.glb");
    check(eacp::Files::readFile(*file)
          == eacp::Files::readFile(ownAssetFile("CheckerCube.glb")));
};

auto tBundledImports = test("BundledAssets/bundledFileImports") = []
{
    auto folder = TemporaryFile {};
    auto file = bundledAssetFile("CheckerCube.glb", folder.path());

    check(file.has_value());

    auto result = importModel(*file);
    check(result.model.has_value(), result.error);
};

auto tBundledMissing = test("BundledAssets/unbundledNameIsEmpty") = []
{
    auto folder = TemporaryFile {};

    check(!bundledAssetFile("NotBundled.glb", folder.path()).has_value());
    check(!bundledAssetFile("CheckerCube.glb", folder.path(), "OtherCategory")
               .has_value());
    check(!eacp::Files::exists(folder.path() / "NotBundled.glb"));
};

auto tBundledBytes = test("BundledAssets/bytesAreReadWithoutAFile") = []
{
    auto bytes = bundledAssetBytes("CheckerCube.glb");
    check(bytes.has_value());

    auto expected = eacp::Files::readFile(ownAssetFile("CheckerCube.glb"));
    if (bytes)
    {
        auto characters = reinterpret_cast<const char*>(bytes->data());
        check(std::string(characters, bytes->getSize()) == expected);
    }

    check(!bundledAssetBytes("NotBundled.glb").has_value());
    check(!bundledAssetBytes("CheckerCube.glb", "OtherCategory").has_value());
};

auto tBundledImportsFromMemory =
    test("BundledAssets/bundledGlbImportsFromMemory") = []
{
    auto fromMemory = importBundledGltf("CheckerCube.glb");
    check(fromMemory.model.has_value(), fromMemory.error);

    auto fromFile = importModel(ownAssetFile("CheckerCube.glb"));
    check(fromFile.model.has_value(), fromFile.error);

    if (fromMemory.model && fromFile.model)
    {
        check(fromMemory.model->meshes.size() == fromFile.model->meshes.size());
        check(fromMemory.model->bounds == fromFile.model->bounds);
    }

    auto missing = importBundledGltf("NotBundled.glb");
    check(!missing.model.has_value());
    check(missing.error == "No bundled asset named NotBundled.glb");
};

auto tBundledDirectory = test("BundledAssets/directoryIsInTheAppCache") = []
{
    check(bundledAssetDirectory()
          == FilePath::appCacheDirectory() / "BundledAssets");
};
