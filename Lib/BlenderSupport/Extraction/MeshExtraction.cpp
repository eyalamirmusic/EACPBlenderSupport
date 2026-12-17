#include "MeshExtraction.h"

#include "../Scene/SceneTraversal.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace BlenderSupport
{
namespace
{
constexpr int unusedKeyPart = -2;

struct GroupKey final
{
    bool operator==(const GroupKey&) const = default;

    int nodeIndex = unusedKeyPart;
    int meshIndex = unusedKeyPart;
    int primitiveIndex = unusedKeyPart;
    int materialIndex = unusedKeyPart;
};

struct MeshDraw final
{
    int nodeIndex = -1;
    int meshIndex = -1;
    Mat4 transform;
};

struct VertexTransform final
{
    static VertexTransform make(const Mat4& transform)
    {
        auto determinant = transform.linearDeterminant();
        auto isSingular = std::abs(determinant) < 1e-12f;

        return {transform,
                isSingular ? transform : transform.inverted().transposed(),
                determinant < 0.f};
    }

    Mat4 positionMatrix;
    Mat4 normalMatrix;
    bool mirrored = false;
};

struct Extractor final
{
    Extractor(const Model& modelToUse, const MeshExtractionOptions& optionsToUse)
        : model(modelToUse)
        , options(optionsToUse)
    {
    }

    Vector<ExtractedMesh> extract()
    {
        auto draws = collectMeshDraws();

        if (options.transforms == NodeTransforms::BakeIntoVertices)
        {
            for (const auto& draw: draws)
                bakeDraw(draw);

            placeBakedMeshesAtTheOrigin();
        }
        else
        {
            for (const auto& draw: draws)
                placeDraw(draw);
        }

        return std::move(meshes);
    }

private:
    Vector<MeshDraw> collectMeshDraws() const
    {
        auto draws = Vector<MeshDraw> {};

        visitSceneNodes(
            model,
            [&](int nodeIndex, const Mat4& world)
            {
                const auto& node = model.nodes[nodeIndex];

                if (node.meshIndex < 0 || node.meshIndex >= model.meshes.size())
                {
                    return;
                }

                for (const auto& instance: instanceMatrices(node))
                    draws.add(
                        MeshDraw {nodeIndex, node.meshIndex, world * instance});
            });

        return draws;
    }

    GroupKey makeBakedKey(const MeshDraw& draw,
                          int primitiveIndex,
                          int materialIndex) const
    {
        switch (options.grouping)
        {
            case MeshGrouping::OnePerMaterial:
                return {.materialIndex = materialIndex};
            case MeshGrouping::OnePerPrimitive:
                return {.nodeIndex = draw.nodeIndex,
                        .meshIndex = draw.meshIndex,
                        .primitiveIndex = primitiveIndex};
            case MeshGrouping::OneForEverything:
                break;
        }

        return {};
    }

    GroupKey
        makePlacedKey(int meshIndex, int primitiveIndex, int materialIndex) const
    {
        switch (options.grouping)
        {
            case MeshGrouping::OnePerMaterial:
                return {.meshIndex = meshIndex, .materialIndex = materialIndex};
            case MeshGrouping::OnePerPrimitive:
                return {.meshIndex = meshIndex, .primitiveIndex = primitiveIndex};
            case MeshGrouping::OneForEverything:
                break;
        }

        return {.meshIndex = meshIndex};
    }

    static bool isExtractable(const Primitive& primitive)
    {
        return primitive.topology == Topology::Triangles
               && !primitive.vertices.empty();
    }

    int getMaterialIndexForGroup(int materialIndex) const
    {
        if (options.grouping == MeshGrouping::OneForEverything)
            return -1;

        return materialIndex >= 0 && materialIndex < model.materials.size()
                   ? materialIndex
                   : -1;
    }

    int findOrAddGroup(const GroupKey& key, int materialIndex)
    {
        for (int index = 0; index < keys.size(); ++index)
            if (keys[index] == key)
                return index;

        keys.add(key);
        meshes.add(ExtractedMesh {});
        groupNodes.add(unusedKeyPart);

        auto& mesh = meshes.back();
        mesh.materialIndex = materialIndex;
        mesh.meshIndex = unusedKeyPart;

        if (materialIndex >= 0)
        {
            mesh.materialName = model.materials[materialIndex].name;
            mesh.materialColour =
                options.palette.getLinearColourFor(model.materials[materialIndex]);
        }

        return meshes.size() - 1;
    }

    static void noteSource(int& recorded, int source)
    {
        if (recorded == unusedKeyPart)
            recorded = source;
        else if (recorded != source)
            recorded = -1;
    }

    void bakeDraw(const MeshDraw& draw)
    {
        const auto& sourceMesh = model.meshes[draw.meshIndex];
        auto transform = VertexTransform::make(draw.transform);

        for (int index = 0; index < sourceMesh.primitives.size(); ++index)
        {
            const auto& primitive = sourceMesh.primitives[index];

            if (!isExtractable(primitive))
                continue;

            auto materialIndex = getMaterialIndexForGroup(primitive.materialIndex);
            auto groupIndex = findOrAddGroup(
                makeBakedKey(draw, index, materialIndex), materialIndex);
            auto& mesh = meshes[groupIndex];

            noteSource(mesh.meshIndex, draw.meshIndex);
            noteSource(groupNodes[groupIndex], draw.nodeIndex);
            appendPrimitive(mesh, primitive, &transform);
        }
    }

    void placeBakedMeshesAtTheOrigin()
    {
        for (int index = 0; index < meshes.size(); ++index)
            meshes[index].placements.add(
                MeshPlacement {groupNodes[index], {}, false});
    }

    void placeDraw(const MeshDraw& draw)
    {
        const auto& sourceMesh = model.meshes[draw.meshIndex];
        auto groupsOfThisMesh = Vector<int> {};
        auto isFirstDraw = !extractedMeshIndices.contains(draw.meshIndex);

        for (int index = 0; index < sourceMesh.primitives.size(); ++index)
        {
            const auto& primitive = sourceMesh.primitives[index];

            if (!isExtractable(primitive))
                continue;

            auto materialIndex = getMaterialIndexForGroup(primitive.materialIndex);
            auto groupIndex = findOrAddGroup(
                makePlacedKey(draw.meshIndex, index, materialIndex), materialIndex);
            auto& mesh = meshes[groupIndex];
            mesh.meshIndex = draw.meshIndex;

            if (isFirstDraw)
                appendPrimitive(mesh, primitive, nullptr);

            if (!groupsOfThisMesh.contains(groupIndex))
                groupsOfThisMesh.add(groupIndex);
        }

        extractedMeshIndices.add(draw.meshIndex);

        auto placement = MeshPlacement {draw.nodeIndex,
                                        draw.transform,
                                        draw.transform.linearDeterminant() < 0.f};

        for (auto groupIndex: groupsOfThisMesh)
            meshes[groupIndex].placements.add(placement);
    }

    Vec4 getMaterialColourForPrimitive(const Primitive& primitive) const
    {
        return options.palette.getLinearColourFor(model, primitive.materialIndex);
    }

    Vec4 getVertexColour(const Vertex& vertex, const Vec4& materialColour) const
    {
        switch (options.colours)
        {
            case VertexColours::FromMesh:
                return vertex.colour;
            case VertexColours::FromMaterial:
                return materialColour;
            case VertexColours::FromMeshTimesMaterial:
                return vertex.colour * materialColour;
            case VertexColours::Omit:
                break;
        }

        return vertex.colour;
    }

    void appendPrimitive(ExtractedMesh& mesh,
                         const Primitive& primitive,
                         const VertexTransform* transform) const
    {
        const auto& attributes = options.attributes;
        auto firstIndex = static_cast<std::uint32_t>(mesh.numVertices);
        auto materialColour = getMaterialColourForPrimitive(primitive);

        for (const auto& vertex: primitive.vertices)
        {
            auto position = vertex.position;
            auto normal = vertex.normal;
            auto tangent = vertex.tangent;

            if (transform != nullptr)
            {
                position = transformPoint(transform->positionMatrix, position);
                normal =
                    normalize(transformDirection(transform->normalMatrix, normal));
                auto direction = normalize(
                    transformDirection(transform->positionMatrix, tangent.xyz()));
                auto handedness = transform->mirrored ? -tangent.w : tangent.w;
                tangent = {direction.x, direction.y, direction.z, handedness};
            }

            mesh.bounds.include(position);
            mesh.boundingRadius = std::max(mesh.boundingRadius, length(position));

            if (attributes.positions)
                mesh.positions.add(position);

            if (attributes.normals)
                mesh.normals.add(normal);

            if (attributes.tangents)
                mesh.tangents.add(tangent);

            if (attributes.uv0)
                mesh.uv0.add(vertex.uv0);

            if (attributes.uv1)
                mesh.uv1.add(vertex.uv1);

            if (options.colours != VertexColours::Omit)
                mesh.colours.add(getVertexColour(vertex, materialColour));
        }

        mesh.numVertices += primitive.vertices.size();
        appendTriangleIndices(mesh, primitive, firstIndex, transform);
    }

    static void appendTriangleIndices(ExtractedMesh& mesh,
                                      const Primitive& primitive,
                                      std::uint32_t firstIndex,
                                      const VertexTransform* transform)
    {
        auto reverseWinding = transform != nullptr && transform->mirrored;
        auto numVertices = static_cast<std::uint32_t>(primitive.vertices.size());
        auto numCorners = primitive.indices.empty() ? primitive.vertices.size()
                                                    : primitive.indices.size();
        auto numTriangles = numCorners / 3;

        auto getCorner = [&](int corner)
        {
            return primitive.indices.empty() ? static_cast<std::uint32_t>(corner)
                                             : primitive.indices[corner];
        };

        for (int triangle = 0; triangle < numTriangles; ++triangle)
        {
            auto first = getCorner(triangle * 3);
            auto second = getCorner(triangle * 3 + 1);
            auto third = getCorner(triangle * 3 + 2);

            if (first >= numVertices || second >= numVertices
                || third >= numVertices)
                continue;

            if (reverseWinding)
                std::swap(second, third);

            mesh.indices.add(firstIndex + first);
            mesh.indices.add(firstIndex + second);
            mesh.indices.add(firstIndex + third);
        }
    }

    const Model& model;
    const MeshExtractionOptions& options;
    Vector<ExtractedMesh> meshes;
    Vector<GroupKey> keys;
    Vector<int> groupNodes;
    Vector<int> extractedMeshIndices;
};
} // namespace

Vector<ExtractedMesh> extractMeshes(const Model& model,
                                    const MeshExtractionOptions& options)
{
    return Extractor {model, options}.extract();
}

const ExtractedMesh* findExtractedMesh(const Vector<ExtractedMesh>& meshes,
                                       std::string_view materialName)
{
    for (const auto& mesh: meshes)
        if (mesh.materialName == materialName)
            return &mesh;

    return nullptr;
}
} // namespace BlenderSupport
