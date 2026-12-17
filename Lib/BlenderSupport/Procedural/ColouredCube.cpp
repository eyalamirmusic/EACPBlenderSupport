#include "ColouredCube.h"

#include "Quads.h"

#include <utility>

namespace BlenderSupport
{
namespace
{
Primitive colouredCubeFaces()
{
    auto primitive = Primitive {};
    primitive.materialIndex = 0;

    appendQuad(primitive,
               {{{-0.5f, -0.5f, 0.5f},
                 {0.5f, -0.5f, 0.5f},
                 {0.5f, 0.5f, 0.5f},
                 {-0.5f, 0.5f, 0.5f}}},
               {0.f, 0.f, 1.f},
               {0.85f, 0.35f, 0.30f, 1.f});

    appendQuad(primitive,
               {{{0.5f, -0.5f, -0.5f},
                 {-0.5f, -0.5f, -0.5f},
                 {-0.5f, 0.5f, -0.5f},
                 {0.5f, 0.5f, -0.5f}}},
               {0.f, 0.f, -1.f},
               {0.30f, 0.72f, 0.85f, 1.f});

    appendQuad(primitive,
               {{{0.5f, -0.5f, 0.5f},
                 {0.5f, -0.5f, -0.5f},
                 {0.5f, 0.5f, -0.5f},
                 {0.5f, 0.5f, 0.5f}}},
               {1.f, 0.f, 0.f},
               {0.36f, 0.78f, 0.42f, 1.f});

    appendQuad(primitive,
               {{{-0.5f, -0.5f, -0.5f},
                 {-0.5f, -0.5f, 0.5f},
                 {-0.5f, 0.5f, 0.5f},
                 {-0.5f, 0.5f, -0.5f}}},
               {-1.f, 0.f, 0.f},
               {0.84f, 0.40f, 0.78f, 1.f});

    appendQuad(primitive,
               {{{-0.5f, 0.5f, 0.5f},
                 {0.5f, 0.5f, 0.5f},
                 {0.5f, 0.5f, -0.5f},
                 {-0.5f, 0.5f, -0.5f}}},
               {0.f, 1.f, 0.f},
               {0.92f, 0.76f, 0.28f, 1.f});

    appendQuad(primitive,
               {{{-0.5f, -0.5f, -0.5f},
                 {0.5f, -0.5f, -0.5f},
                 {0.5f, -0.5f, 0.5f},
                 {-0.5f, -0.5f, 0.5f}}},
               {0.f, -1.f, 0.f},
               {0.34f, 0.46f, 0.88f, 1.f});

    return primitive;
}
} // namespace

Model makeColouredCube()
{
    auto model = Model {};

    auto material = Material {};
    material.name = "FallbackCube";
    material.roughnessFactor = 0.6f;
    material.metallicFactor = 0.f;
    model.materials.add(material);

    auto mesh = Mesh {};
    mesh.name = "Cube";
    mesh.primitives.add(colouredCubeFaces());
    mesh.bounds = mesh.primitives[0].bounds;
    model.bounds = mesh.bounds;
    model.meshes.add(std::move(mesh));

    auto node = Node {};
    node.name = "Cube";
    node.meshIndex = 0;
    model.nodes.add(std::move(node));

    auto scene = Scene {};
    scene.name = "Default";
    scene.roots.add(0);
    model.scenes.add(std::move(scene));
    model.defaultScene = 0;

    return model;
}
} // namespace BlenderSupport
