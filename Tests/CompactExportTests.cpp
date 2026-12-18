#include "DrawnCorners.h"

#include <eacp/Core/Utils/Files.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#ifdef EACP_MODELS_OWN_ASSET_DIRECTORY
using namespace nano;
using namespace EACPModels;
using namespace DrawnCorners;

namespace
{
FilePath compactAsset(std::string_view name)
{
    return FilePath(EACP_MODELS_OWN_ASSET_DIRECTORY) / name;
}

Model importCompactAsset(std::string_view name)
{
    auto result = importGltf(compactAsset(name));
    check(result.model.has_value(), std::string(name) + ": " + result.error);
    return result.model ? *result.model : Model {};
}

std::size_t compactAssetSize(std::string_view name)
{
    return eacp::Files::readFile(compactAsset(name)).size();
}

// A 14-bit step of the largest extent: a quantised position at the default
// 16 bits lands within an eighth of it.
Tolerances quantizedTolerances(const Model& full)
{
    auto tolerances = Tolerances {};
    tolerances.position = largestExtent(full) / 8191.f;
    tolerances.normalCosine = 0.999f;
    tolerances.textureCoordinate = 2.f / 65535.f;
    return tolerances;
}

const Primitive& onlyPrimitiveOf(const Model& model, std::string_view meshName)
{
    for (const auto& mesh: model.meshes)
        if (mesh.name == meshName && mesh.primitives.size() == 1)
            return mesh.primitives[0];

    check(false,
          std::string("no single-primitive mesh named ") + std::string(meshName));
    static auto none = Primitive {};
    return none;
}

Vec3 cornerFaceNormal(const Primitive& p, int corner)
{
    auto first = corner - corner % 3;
    auto a = p.vertices[p.indices[first]].position;
    auto b = p.vertices[p.indices[first + 1]].position;
    auto c = p.vertices[p.indices[first + 2]].position;
    return normalize(cross(b - a, c - a));
}

int countCornersNotFacingTheirFace(const Primitive& p)
{
    auto count = 0;
    for (int corner = 0; corner < p.indices.size(); ++corner)
        if (dot(p.vertices[p.indices[corner]].normal, cornerFaceNormal(p, corner))
            < 0.9999f)
            ++count;
    return count;
}

int countDistinctNormalsAt(const Primitive& p, const Vec3& position)
{
    auto normals = Vector<Vec3> {};
    for (const auto& vertex: p.vertices)
    {
        if (length(vertex.position - position) > 1e-4f)
            continue;
        auto isNew = true;
        for (const auto& seen: normals)
            isNew = isNew && dot(seen, vertex.normal) < 0.999f;
        if (isNew)
            normals.add(vertex.normal);
    }
    return normals.size();
}
} // namespace

auto tFlatCube = test("ExportShading/flatFacesKeepTheirFaceNormals") = []
{
    auto model = importCompactAsset("ShadingSampler.glb");
    const auto& cube = onlyPrimitiveOf(model, "FlatCube");

    check(cube.vertices.size() == 24);
    check(countCornersNotFacingTheirFace(cube) == 0);
};

auto tExportedSmoothSphere = test("ExportShading/smoothFacesShareRadialNormals") = []
{
    auto model = importCompactAsset("ShadingSampler.glb");
    const auto& sphere = onlyPrimitiveOf(model, "SmoothSphere");

    auto notRadial = 0;
    for (const auto& vertex: sphere.vertices)
        if (dot(vertex.normal, normalize(vertex.position)) < 0.99f)
            ++notRadial;

    check(notRadial == 0);
    check(countCornersNotFacingTheirFace(sphere) > 0);
};

auto tAngleCylinder =
    test("ExportShading/smoothByAngleKeepsCapsFlatAndTheSideSmooth") = []
{
    auto model = importCompactAsset("ShadingSampler.glb");
    const auto& cylinder = onlyPrimitiveOf(model, "AngleCylinder");

    auto wrong = 0;
    for (int corner = 0; corner < cylinder.indices.size(); ++corner)
    {
        const auto& vertex = cylinder.vertices[cylinder.indices[corner]];
        auto face = cornerFaceNormal(cylinder, corner);
        auto onCap = std::abs(face.y) > 0.99f;
        auto radial = normalize(Vec3 {vertex.position.x, 0.f, vertex.position.z});
        auto expected = onCap ? Vec3 {0.f, face.y > 0 ? 1.f : -1.f, 0.f} : radial;
        if (dot(vertex.normal, expected) < 0.99f)
            ++wrong;
    }
    check(wrong == 0);
};

auto tSharpTorus = test("ExportShading/sharpEdgesSplitASmoothMesh") = []
{
    auto model = importCompactAsset("ShadingSampler.glb");
    const auto& torus = onlyPrimitiveOf(model, "SharpTorus");

    auto distanceFromCentre = [](const Vertex& a, const Vertex& b)
    { return length(a.position) < length(b.position); };
    auto innerPoint = std::min_element(torus.vertices.begin(),
                                       torus.vertices.end(),
                                       distanceFromCentre)
                          ->position;
    auto outerPoint = std::max_element(torus.vertices.begin(),
                                       torus.vertices.end(),
                                       distanceFromCentre)
                          ->position;

    check(countDistinctNormalsAt(torus, outerPoint) == 2, "the sharp ring splits");
    check(countDistinctNormalsAt(torus, innerPoint) == 1, "the rest is smooth");
};

auto tQuantized = test("CompactExport/quantizedMatchesTheFullExport") = []
{
    auto full = importCompactAsset("ShadingSampler.glb");
    auto quantized = importCompactAsset("ShadingSampler-Quantized.glb");

    check(quantized.warnings.empty());
    checkSameCorners(full, quantized, quantizedTolerances(full));
    check(compactAssetSize("ShadingSampler-Quantized.glb")
          < compactAssetSize("ShadingSampler.glb") * 2 / 3);

    check(quantized.nodes.size() == full.nodes.size(),
          "the dequantising children fold back into their parents");
    auto sameNodes = quantized.nodes.size() == full.nodes.size();
    for (int i = 0; sameNodes && i < full.nodes.size(); ++i)
        sameNodes = full.nodes[i].name == quantized.nodes[i].name
                    && full.nodes[i].meshIndex == quantized.nodes[i].meshIndex
                    && full.nodes[i].children == quantized.nodes[i].children;
    check(sameNodes, "each node keeps its name, mesh and children");
};

auto tGameMarkers = test("CompactExport/markersAndCollisionMatchTheFullExport") = []
{
    auto full = importCompactAsset("GameMarkers.glb");
    auto compact = importCompactAsset("GameMarkers-Compact.glb");

    check(compact.nodes.size() == full.nodes.size());
    check(findMarkers(compact).size() == findMarkers(full).size(),
          "a quantised mesh's node is no empty");
    for (const auto& marker: findMarkers(full))
    {
        auto found = findMarker(compact, marker.name);
        check(found.has_value() && length(found->position - marker.position) < 1e-5f
                  && found->extras.empty() == marker.extras.empty(),
              marker.name);
    }

    check(compact.collisionVolumes.size() == full.collisionVolumes.size());
    for (int i = 0;
         i < std::min(compact.collisionVolumes.size(), full.collisionVolumes.size());
         ++i)
    {
        const auto& a = full.collisionVolumes[i];
        const auto& b = compact.collisionVolumes[i];
        check(a.name == b.name && a.kind == b.kind && a.shape == b.shape, a.name);
        check(length(a.box.centre - b.box.centre) < 1e-5f
                  && length(a.box.halfExtents - b.box.halfExtents) < 1e-5f,
              a.name + " keeps its box");
        check(a.points == b.points && a.indices == b.indices,
              a.name + " keeps its exact shape");
    }

    auto tolerances = quantizedTolerances(full);
    tolerances.normalCosine = 0.998f;
    checkSameCorners(full, compact, tolerances);
};

auto tCompact = test("CompactExport/quantizedAndMeshoptMatchesTheFullExport") = []
{
    auto full = importCompactAsset("ShadingSampler.glb");
    auto compact = importCompactAsset("ShadingSampler-Compact.glb");

    check(compact.warnings.empty());
    auto tolerances = quantizedTolerances(full);
    tolerances.normalCosine = 0.998f;
    checkSameCorners(full, compact, tolerances);
    check(compactAssetSize("ShadingSampler-Compact.glb")
          < compactAssetSize("ShadingSampler-Quantized.glb"));
};

auto tBare = test("CompactExport/leftOutAttributesAreEmpty") = []
{
    auto full = importCompactAsset("ShadingSampler.glb");
    auto bare = importCompactAsset("ShadingSampler-Bare.glb");

    auto tolerances = quantizedTolerances(full);
    tolerances.normalCosine = 0.998f;
    tolerances.tangents = false;
    tolerances.textureCoordinates = false;
    checkSameCorners(full, bare, tolerances);

    auto withAttributes = 0;
    for (const auto& mesh: bare.meshes)
        for (const auto& primitive: mesh.primitives)
            for (const auto& vertex: primitive.vertices)
                if (vertex.uv0 != Vec2 {} || vertex.tangent != Vec4 {})
                    ++withAttributes;

    check(withAttributes == 0);
    check(onlyPrimitiveOf(bare, "SmoothSphere").vertices.size()
          < onlyPrimitiveOf(full, "SmoothSphere").vertices.size());
    check(compactAssetSize("ShadingSampler-Bare.glb")
          < compactAssetSize("ShadingSampler-Compact.glb"));
};

auto tMeshopt = test("CompactExport/blendersOwnMeshoptMatchesTheFullExport") = []
{
    auto full = importCompactAsset("ShadingSampler.glb");
    auto meshopt = importCompactAsset("ShadingSampler-Meshopt.glb");

    // Blender packs floats with meshopt's exponential filter: 12 bits of
    // mantissa, shared across each vector.
    auto tolerances = Tolerances {};
    tolerances.position = largestExtent(full) / 2048.f;
    tolerances.normalCosine = 0.999f;
    tolerances.textureCoordinate = 1e-5f;
    tolerances.tangents = true;
    checkSameCorners(full, meshopt, tolerances);
};

auto tSkinned = test("CompactExport/skinnedMeshesKeepFloatPositions") = []
{
    auto full = importCompactAsset("TwoBoneRig.glb");
    auto compact = importCompactAsset("TwoBoneRig-Compact.glb");

    auto tolerances = Tolerances {};
    tolerances.normalCosine = 0.998f;
    tolerances.tangents = false;
    tolerances.textureCoordinates = false;
    checkSameCorners(full, compact, tolerances);

    check(compact.skins.size() == full.skins.size());
    check(compact.animations.size() == full.animations.size());
    check(compact.nodes.size() == full.nodes.size(), "no node is added");
    check(compact.bounds == full.bounds);

    if (!compact.meshes.empty() && !full.meshes.empty())
    {
        const auto& a = full.meshes[0].primitives[0].vertices;
        const auto& b = compact.meshes[0].primitives[0].vertices;
        auto sameSkin = a.size() == b.size();
        for (int i = 0; sameSkin && i < a.size(); ++i)
            sameSkin =
                a[i].joints[0] == b[i].joints[0] && a[i].weights == b[i].weights;
        check(sameSkin, "joints and weights are kept exactly");
    }
};

auto tLitRoom = test("CompactExport/sceneWithLightsCameraAndAnimation") = []
{
    auto full = importCompactAsset("LitRoom.glb");
    auto compact = importCompactAsset("LitRoom-Compact.glb");

    auto tolerances = quantizedTolerances(full);
    tolerances.normalCosine = 0.998f;
    checkSameCorners(full, compact, tolerances);

    check(compact.lights.size() == full.lights.size());
    check(compact.cameras.size() == full.cameras.size());
    check(compact.animations.size() == full.animations.size());
    check(compact.materials.size() == full.materials.size());
    check(compact.images.size() == full.images.size());

    auto size = full.bounds.size();
    auto drift = length(compact.bounds.minimum - full.bounds.minimum)
                 + length(compact.bounds.maximum - full.bounds.maximum);
    check(drift < length(size) / 1000.f);
};

auto tExtraction = test("CompactExport/extractedMeshesMatchTheFullExport") = []
{
    auto processing = MeshProcessing {};
    processing.normals = NormalShading::SmoothByAngle;
    processing.weldVertices = true;
    auto full = importGltf(compactAsset("ShadingSampler.glb"), processing);
    auto compact = importGltf(compactAsset("ShadingSampler-Bare.glb"), processing);
    check(full.model.has_value() && compact.model.has_value());
    if (!full.model || !compact.model)
        return;

    auto expected = extractMeshes(*full.model);
    auto actual = extractMeshes(*compact.model);
    check(expected.size() == actual.size());

    auto tolerance = largestExtent(*full.model) / 4096.f;
    for (int i = 0; i < std::min(expected.size(), actual.size()); ++i)
    {
        check(expected[i].getNumTriangles() == actual[i].getNumTriangles());
        check(length(expected[i].bounds.minimum - actual[i].bounds.minimum)
                  < tolerance
              && length(expected[i].bounds.maximum - actual[i].bounds.maximum)
                     < tolerance);
    }
};

auto tLevelsOfDetail = test("CompactExport/levelsOfDetailKeepTheirChains") = []
{
    auto full = importCompactAsset("LevelsOfDetail.glb");
    auto compact = importCompactAsset("LevelsOfDetail-Compact.glb");

    check(compact.levelOfDetailChains.size() == full.levelOfDetailChains.size());
    check(compact.nodes.size() == full.nodes.size(), "no node is added");
    check(compact.meshes.size() == full.meshes.size());
    check(compactAssetSize("LevelsOfDetail-Compact.glb")
          < compactAssetSize("LevelsOfDetail.glb") / 2);

    auto tolerances = Tolerances {};
    tolerances.normalCosine = 0.998f;
    tolerances.textureCoordinate = 2.f / 65535.f;

    for (int c = 0; c < std::min(full.levelOfDetailChains.size(),
                                 compact.levelOfDetailChains.size());
         ++c)
    {
        const auto& expected = full.levelOfDetailChains[c];
        const auto& actual = compact.levelOfDetailChains[c];
        check(expected.levels.size() == actual.levels.size());

        for (int l = 0; l < std::min(expected.levels.size(), actual.levels.size());
             ++l)
        {
            auto meshAsDrawn = [](const Model& model, int meshIndex)
            {
                auto drawn = DrawnMesh {model.meshes[meshIndex].name, {}};
                for (const auto& primitive: model.meshes[meshIndex].primitives)
                    for (auto index: primitive.indices)
                    {
                        const auto& v = primitive.vertices[index];
                        drawn.corners.add({v.position, v.normal, v.tangent, v.uv0});
                    }
                return drawn;
            };

            auto a = meshAsDrawn(full, expected.levels[l].meshIndex);
            auto b = meshAsDrawn(compact, actual.levels[l].meshIndex);
            check(a.corners.size() == b.corners.size(), a.name);
            if (a.corners.size() != b.corners.size())
                continue;

            auto found = countMismatches(a, b, tolerances);
            check(found.position == 0 && found.normal == 0 && found.tangent == 0
                      && found.textureCoordinate == 0,
                  a.name);
        }
    }
};
#endif
