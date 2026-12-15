#include <BlenderSupport/BlenderSupport.h>

#include <NanoTest/NanoTest.h>

using namespace nano;
using namespace BlenderSupport;

auto tGltf = test("ModelFormat/gltfExtensions") = []
{
    check(formatFromPath("scene.gltf") == ModelFormat::GLTF);
    check(formatFromPath("Models/Scene.GLTF") == ModelFormat::GLTF, "any case");
};

auto tGlb = test("ModelFormat/glbExtensions") = []
{
    check(formatFromPath("scene.glb") == ModelFormat::GLB);
    check(formatFromPath("scene.Glb") == ModelFormat::GLB, "any case");
};

auto tUnknown = test("ModelFormat/otherFilesAreUnknown") = []
{
    check(formatFromPath("scene.blend") == ModelFormat::Unknown);
    check(formatFromPath("scene") == ModelFormat::Unknown, "no extension");
    check(formatFromPath("") == ModelFormat::Unknown, "empty path");
};
