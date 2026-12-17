#include "GltfInternal.h"

#include <cstdint>
#include <string_view>

namespace BlenderSupport::Detail
{
namespace
{
constexpr std::string_view dequantizingNodeExtra = "eacpDequantizesParentMesh";

bool isDequantizingChild(const Model& model, int nodeIndex)
{
    const auto& node = model.nodes[nodeIndex];

    if (!node.extras.getBool(dequantizingNodeExtra).value_or(false))
        return false;

    auto hasOnlyAMesh = node.meshIndex >= 0 && node.meshIndex < model.meshes.size()
                        && node.children.empty() && node.skinIndex < 0
                        && node.cameraIndex < 0 && node.lightIndex < 0
                        && node.instances.empty();
    auto parentHasNoMesh = node.parent >= 0 && node.parent < model.nodes.size()
                           && model.nodes[node.parent].meshIndex < 0;
    return hasOnlyAMesh && parentHasNoMesh;
}

void bakeTransformIntoMesh(Mesh& mesh, const Mat4& transform)
{
    mesh.bounds = {};

    for (auto& primitive: mesh.primitives)
    {
        for (auto& vertex: primitive.vertices)
            vertex.position = transformPoint(transform, vertex.position);

        primitive.bounds = {};
        for (auto index: primitive.indices)
            primitive.bounds.include(primitive.vertices[index].position);

        mesh.bounds.include(primitive.bounds);
    }
}

void removeChild(Node& parent, int child)
{
    auto kept = Vector<int> {};
    for (auto index: parent.children)
        if (index != child)
            kept.add(index);
    parent.children = std::move(kept);
}
} // namespace

void foldDequantizingNodes(Model& model)
{
    auto bakedMeshes = Vector<std::uint8_t> {};
    bakedMeshes.resize(model.meshes.size(), 0);
    auto folded = Vector<std::uint8_t> {};
    folded.resize(model.nodes.size(), 0);

    for (int i = 0; i < model.nodes.size(); ++i)
    {
        if (!isDequantizingChild(model, i))
            continue;

        auto& child = model.nodes[i];
        auto& parent = model.nodes[child.parent];
        const auto& local = child.local;

        if (!bakedMeshes[child.meshIndex])
        {
            bakeTransformIntoMesh(
                model.meshes[child.meshIndex],
                Mat4::fromTRS(local.translation, local.rotation, local.scale));
            bakedMeshes[child.meshIndex] = 1;
        }

        parent.meshIndex = child.meshIndex;
        removeChild(parent, i);
        child.meshIndex = -1;
        child.parent = -1;
        folded[i] = 1;
    }

    while (!model.nodes.empty() && folded[model.nodes.size() - 1])
    {
        folded.pop_back();
        model.nodes.pop_back();
    }
}
} // namespace BlenderSupport::Detail
