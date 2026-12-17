#include <BlenderSupport/BlenderSupport.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/TemporaryFile.h>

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

auto tBundledDirectory = test("BundledAssets/directoryIsInTheAppCache") = []
{
    check(bundledAssetDirectory()
          == FilePath::appCacheDirectory() / "BundledAssets");
};
