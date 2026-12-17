#include <BlenderSupport/BlenderSupport.h>

#include <NanoTest/NanoTest.h>

#include <cmath>
#include <string_view>

using namespace nano;
using namespace BlenderSupport;

namespace
{
Vertex vertexAt(const Vec3& position, const Vec3& normal = {0.f, 0.f, 1.f})
{
    auto vertex = Vertex {};
    vertex.position = position;
    vertex.normal = normal;
    return vertex;
}

// Two triangles of a unit square in the xy plane, every corner its own vertex.
Primitive unweldedSquare()
{
    auto square = Primitive {};
    for (auto corner: {Vec3 {0, 0, 0},
                       Vec3 {1, 0, 0},
                       Vec3 {1, 1, 0},
                       Vec3 {0, 0, 0},
                       Vec3 {1, 1, 0},
                       Vec3 {0, 1, 0}})
    {
        square.indices.add(static_cast<std::uint32_t>(square.vertices.size()));
        square.vertices.add(vertexAt(corner));
    }
    return square;
}

// A unit cube, each face two triangles with their own four vertices.
Primitive flatCube()
{
    auto cube = Primitive {};
    auto addFace = [&](Vec3 origin, Vec3 across, Vec3 up)
    {
        auto normal = normalize(cross(across, up));
        auto first = static_cast<std::uint32_t>(cube.vertices.size());
        for (auto corner:
             {origin, origin + across, origin + across + up, origin + up})
            cube.vertices.add(vertexAt(corner, normal));
        cube.indices.add({first, first + 1, first + 2, first, first + 2, first + 3});
    };

    addFace({0, 0, 1}, {1, 0, 0}, {0, 1, 0});
    addFace({1, 0, 0}, {-1, 0, 0}, {0, 1, 0});
    addFace({1, 0, 1}, {0, 0, -1}, {0, 1, 0});
    addFace({0, 0, 0}, {0, 0, 1}, {0, 1, 0});
    addFace({0, 1, 1}, {1, 0, 0}, {0, 0, -1});
    addFace({0, 0, 0}, {1, 0, 0}, {0, 0, 1});
    return cube;
}

Vec3 faceNormalOfCorner(const Primitive& p, int corner)
{
    auto first = corner - corner % 3;
    auto a = p.vertices[p.indices[first]].position;
    auto b = p.vertices[p.indices[first + 1]].position;
    auto c = p.vertices[p.indices[first + 2]].position;
    return normalize(cross(b - a, c - a));
}

int countCornersOffTheirFaceNormal(const Primitive& p)
{
    auto count = 0;
    for (int corner = 0; corner < p.indices.size(); ++corner)
        if (dot(p.vertices[p.indices[corner]].normal, faceNormalOfCorner(p, corner))
            < 0.9999f)
            ++count;
    return count;
}

// Within about 3 degrees of straight out from the centre: closer than a
// coarse sphere's face normals come at its vertices.
int countVerticesNotFacingOutward(const Primitive& p, const Vec3& centre)
{
    auto count = 0;
    for (const auto& vertex: p.vertices)
        if (dot(vertex.normal, normalize(vertex.position - centre)) < 0.9985f)
            ++count;
    return count;
}

Vector<Vec3> cornerPositions(const Primitive& p)
{
    auto positions = Vector<Vec3> {};
    for (auto index: p.indices)
        positions.add(p.vertices[index].position);
    return positions;
}

bool indicesAreInRange(const Primitive& p)
{
    for (auto index: p.indices)
        if (index >= p.vertices.size())
            return false;
    return true;
}
} // namespace

auto tWeldSquare = test("MeshProcessing/weldMergesIdenticalCorners") = []
{
    auto square = unweldedSquare();
    auto before = cornerPositions(square);

    weldMatchingVertices(square);

    check(square.vertices.size() == 4);
    check(square.indices.size() == 6 && indicesAreInRange(square));
    check(cornerPositions(square) == before, "every corner stays where it was");
};

auto tWeldTolerance =
    test("MeshProcessing/weldMergesWithinThePositionTolerance") = []
{
    auto nearby = unweldedSquare();
    nearby.vertices[3].position.x += 1e-6f;
    weldMatchingVertices(nearby);
    check(nearby.vertices.size() == 4);

    auto apart = unweldedSquare();
    apart.vertices[3].position.x += 1e-3f;
    weldMatchingVertices(apart);
    check(apart.vertices.size() == 5);

    auto coarse = unweldedSquare();
    coarse.vertices[3].position.x += 1e-3f;
    auto tolerances = WeldTolerances {};
    tolerances.position = 1e-2f;
    weldMatchingVertices(coarse, tolerances);
    check(coarse.vertices.size() == 4);
};

auto tWeldAttributes =
    test("MeshProcessing/weldKeepsVerticesWhoseAttributesDiffer") = []
{
    auto seam = unweldedSquare();
    seam.vertices[3].uv0 = {0.5f, 0.f};
    weldMatchingVertices(seam);
    check(seam.vertices.size() == 5, "a UV seam stays split");

    auto cube = flatCube();
    weldMatchingVertices(cube);
    check(cube.vertices.size() == 24, "a hard edge stays split");

    auto tolerances = WeldTolerances {};
    tolerances.normal = 2.f;
    weldMatchingVertices(cube, tolerances);
    check(cube.vertices.size() == 8, "normals ignored, the corners merge");
};

auto tWeldMorphs = test("MeshProcessing/weldComparesMorphTargetsToo") = []
{
    auto square = unweldedSquare();
    auto& target = square.morphTargets.emplace_back();
    target.positions.resize(square.vertices.size());
    target.positions[3] = {0.f, 0.f, 0.5f};

    weldMatchingVertices(square);

    check(square.vertices.size() == 5);
    check(square.morphTargets[0].positions.size() == 5);
    check(indicesAreInRange(square));
};

auto tFlat = test("MeshProcessing/faceNormalsMakeEveryTriangleFlat") = []
{
    auto sphere = makeUvSphere({.radius = 1.f, .segments = 16, .rings = 8});
    check(countCornersOffTheirFaceNormal(sphere) > 0);
    auto before = cornerPositions(sphere);

    replaceNormalsWithFaceNormals(sphere);

    check(countCornersOffTheirFaceNormal(sphere) == 0);
    check(cornerPositions(sphere) == before);
    check(indicesAreInRange(sphere));
};

auto tSmoothCube =
    test("MeshProcessing/smoothByAngleKeepsEdgesSharperThanTheAngle") = []
{
    auto cube = flatCube();
    replaceNormalsWithSmoothNormalsByAngle(cube, 30.f);
    check(countCornersOffTheirFaceNormal(cube) == 0);

    auto rounded = flatCube();
    replaceNormalsWithSmoothNormalsByAngle(rounded, 91.f);
    check(countVerticesNotFacingOutward(rounded, {0.5f, 0.5f, 0.5f}) == 0,
          "every corner points along the cube's diagonal");
};

auto tProcessedSmoothSphere =
    test("MeshProcessing/smoothByAngleRestoresASmoothSphere") = []
{
    auto sphere = makeUvSphere({.radius = 1.f, .segments = 24, .rings = 12});
    auto smoothVertexCount = sphere.vertices.size();
    replaceNormalsWithFaceNormals(sphere);
    check(countVerticesNotFacingOutward(sphere, {}) > 0);

    replaceNormalsWithSmoothNormalsByAngle(sphere, 30.f);
    check(countVerticesNotFacingOutward(sphere, {}) == 0);

    auto tolerances = WeldTolerances {};
    tolerances.tangent = 2.f;
    weldMatchingVertices(sphere, tolerances);
    check(sphere.vertices.size() <= smoothVertexCount,
          "welding takes it back to the vertices it started with");
};

#ifdef BLENDER_OWN_ASSET_DIRECTORY
namespace
{
const Primitive* findPrimitive(const Model& model, std::string_view meshName)
{
    for (const auto& mesh: model.meshes)
        if (mesh.name == meshName && !mesh.primitives.empty())
            return &mesh.primitives[0];
    return nullptr;
}

FilePath shadingSampler(std::string_view name)
{
    return FilePath(BLENDER_OWN_ASSET_DIRECTORY) / name;
}
} // namespace

auto tImportFlat = test("MeshProcessing/importOptionMakesEveryMeshFlat") = []
{
    auto processing = MeshProcessing {};
    processing.normals = NormalShading::Flat;
    auto result = importGltf(shadingSampler("ShadingSampler.glb"), processing);
    check(result.model.has_value(), result.error);
    if (!result.model)
        return;

    for (const auto& mesh: result.model->meshes)
        for (const auto& primitive: mesh.primitives)
        {
            check(countCornersOffTheirFaceNormal(primitive) == 0, mesh.name);

            auto skewed = 0;
            for (const auto& vertex: primitive.vertices)
                if (std::abs(dot(vertex.tangent.xyz(), vertex.normal)) > 1e-3f)
                    ++skewed;
            check(skewed == 0, mesh.name + ": tangents follow the new normals");
        }
};

auto tImportSmoothWeld = test("MeshProcessing/importOptionSmoothsAndWelds") = []
{
    auto processing = MeshProcessing {};
    processing.normals = NormalShading::SmoothByAngle;
    processing.smoothingAngleDegrees = 30.f;
    processing.weldVertices = true;

    auto bare = shadingSampler("ShadingSampler-Bare.glb");
    auto authored = importGltf(bare);
    auto smoothed = importGltf(bare, processing);
    check(authored.model.has_value() && smoothed.model.has_value());
    if (!authored.model || !smoothed.model)
        return;

    auto* cube = findPrimitive(*smoothed.model, "FlatCube");
    auto* sphere = findPrimitive(*smoothed.model, "SmoothSphere");
    auto* authoredSphere = findPrimitive(*authored.model, "SmoothSphere");
    check(cube && sphere && authoredSphere);
    if (!cube || !sphere || !authoredSphere)
        return;

    check(countCornersOffTheirFaceNormal(*cube) == 0, "the cube's edges stay sharp");
    check(cube->vertices.size() == 24);
    check(sphere->vertices.size() <= authoredSphere->vertices.size());
    check(countVerticesNotFacingOutward(*sphere, {}) == 0);
};

auto tImportWeldOnly =
    test("MeshProcessing/weldingAnAuthoredExportKeepsItsShading") = []
{
    auto processing = MeshProcessing {};
    processing.weldVertices = true;
    auto authored = importGltf(shadingSampler("ShadingSampler-Quantized.glb"));
    auto welded =
        importGltf(shadingSampler("ShadingSampler-Quantized.glb"), processing);
    check(authored.model.has_value() && welded.model.has_value());
    if (!authored.model || !welded.model)
        return;

    for (int m = 0; m < authored.model->meshes.size(); ++m)
    {
        const auto& before = authored.model->meshes[m].primitives[0];
        const auto& after = welded.model->meshes[m].primitives[0];
        check(after.vertices.size() <= before.vertices.size());

        auto moved = 0;
        for (int corner = 0; corner < before.indices.size(); ++corner)
        {
            const auto& a = before.vertices[before.indices[corner]];
            const auto& b = after.vertices[after.indices[corner]];
            if (a.position != b.position || dot(a.normal, b.normal) < 0.999f)
                ++moved;
        }
        check(moved == 0, authored.model->meshes[m].name);
    }
};
#endif
