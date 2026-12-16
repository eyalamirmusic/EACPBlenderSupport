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

auto tObjAndBlend = test("ModelFormat/objAndBlendExtensions") = []
{
    check(formatFromPath("scene.obj") == ModelFormat::OBJ);
    check(formatFromPath("scene.OBJ") == ModelFormat::OBJ, "any case");
    check(formatFromPath("scene.blend") == ModelFormat::Blend);
    check(isGltfFormat(ModelFormat::GLB) && isGltfFormat(ModelFormat::GLTF));
    check(!isGltfFormat(ModelFormat::OBJ) && !isGltfFormat(ModelFormat::Blend));
};

auto tUnknown = test("ModelFormat/otherFilesAreUnknown") = []
{
    check(formatFromPath("scene.blend1") == ModelFormat::Unknown, "Blender backup");
    check(formatFromPath("scene.mtl") == ModelFormat::Unknown);
    check(formatFromPath("scene") == ModelFormat::Unknown, "no extension");
    check(formatFromPath("") == ModelFormat::Unknown, "empty path");
};
