#include "GroundAndCube.h"

#include "Quads.h"

namespace BlenderSupport
{
namespace
{
Material greyMaterial()
{
    auto material = Material {};
    material.baseColourFactor = {0.8f, 0.8f, 0.8f, 1.f};
    material.metallicFactor = 0.f;
    material.roughnessFactor = 0.9f;
    return material;
}

void addMeshNode(Model& model, const Primitive& primitive)
{
    auto mesh = Mesh {};
    mesh.bounds = primitive.bounds;
    mesh.primitives.add(primitive);
    model.meshes.add(mesh);
    model.bounds.include(mesh.bounds);

    auto node = Node {};
    node.meshIndex = model.meshes.size() - 1;
    model.nodes.add(node);
}

Primitive ground()
{
    auto primitive = Primitive {};
    primitive.materialIndex = 0;
    appendParallelogram(
        primitive, {-2.f, 0.f, 2.f}, {4.f, 0.f, 0.f}, {0.f, 0.f, -4.f});
    return primitive;
}

Primitive floatingCube()
{
    constexpr auto h = 0.3f;
    auto c = Vec3 {0.f, 0.8f, 0.f};
    auto at = [&](float x, float y, float z) { return c + Vec3 {x, y, z} * h; };

    auto cube = Primitive {};
    cube.materialIndex = 0;
    appendParallelogram(cube, at(-1, -1, 1), {2 * h, 0, 0}, {0, 2 * h, 0});
    appendParallelogram(cube, at(1, -1, -1), {-2 * h, 0, 0}, {0, 2 * h, 0});
    appendParallelogram(cube, at(1, -1, 1), {0, 0, -2 * h}, {0, 2 * h, 0});
    appendParallelogram(cube, at(-1, -1, -1), {0, 0, 2 * h}, {0, 2 * h, 0});
    appendParallelogram(cube, at(-1, 1, 1), {2 * h, 0, 0}, {0, 0, -2 * h});
    appendParallelogram(cube, at(-1, -1, -1), {2 * h, 0, 0}, {0, 0, 2 * h});
    return cube;
}
} // namespace

Model makeGroundAndCube(bool withCube)
{
    auto model = Model {};
    model.materials.add(greyMaterial());
    addMeshNode(model, ground());

    if (withCube)
        addMeshNode(model, floatingCube());

    return model;
}
} // namespace BlenderSupport
