#include "CollisionVolumes.h"

#include "SceneTraversal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <tuple>

namespace BlenderSupport
{
namespace
{
std::string toLowerCase(std::string_view text)
{
    auto lower = std::string(text);

    for (auto& character: lower)
    {
        auto byte = static_cast<unsigned char>(character);
        character = static_cast<char>(std::tolower(byte));
    }

    return lower;
}

Vec3 absolute(const Vec3& v)
{
    return {std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)};
}

Vec3 multiplyComponents(const Vec3& a, const Vec3& b)
{
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}

bool isNearlyAlongAnAxis(const Vec3& direction, float tolerance)
{
    auto largest = std::max(
        {std::fabs(direction.x), std::fabs(direction.y), std::fabs(direction.z)});
    return largest >= 1.f - tolerance;
}

Bounds makeEmptyCubeBounds()
{
    auto bounds = Bounds {};
    bounds.include(Vec3 {-1, -1, -1});
    bounds.include(Vec3 {1, 1, 1});
    return bounds;
}

// The cube's corners, numbered as OrientedBox::corner numbers them, and its
// twelve outward-facing triangles.
void addCubeTriangles(CollisionVolume& volume, const Bounds& local)
{
    for (int index = 0; index < 8; ++index)
    {
        auto corner = Vec3 {index & 1 ? local.maximum.x : local.minimum.x,
                            index & 2 ? local.maximum.y : local.minimum.y,
                            index & 4 ? local.maximum.z : local.minimum.z};
        volume.points.add(transformPoint(volume.world, corner));
    }

    constexpr std::uint32_t cubeTriangles[] {0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5,
                                             0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3,
                                             0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6};

    for (auto index: cubeTriangles)
        volume.indices.add(index);
}

using PositionKey = std::tuple<float, float, float>;

void addWeldedMeshTriangles(CollisionVolume& volume, const Mesh& mesh)
{
    auto pointIndices = std::map<PositionKey, std::uint32_t> {};

    auto weld = [&](const Vec3& position)
    {
        auto key = PositionKey {position.x, position.y, position.z};
        auto found = pointIndices.find(key);

        if (found != pointIndices.end())
            return found->second;

        auto index = static_cast<std::uint32_t>(volume.points.size());
        pointIndices.emplace(key, index);
        volume.points.add(transformPoint(volume.world, position));
        return index;
    };

    for (const auto& primitive: mesh.primitives)
    {
        if (primitive.topology != Topology::Triangles)
            continue;

        auto vertexCount = primitive.vertices.size();
        auto hasIndices = !primitive.indices.empty();
        auto cornerCount = hasIndices ? primitive.indices.size() : vertexCount;

        auto vertexAtCorner = [&](int corner)
        {
            return hasIndices ? static_cast<int>(primitive.indices[corner]) : corner;
        };

        for (int first = 0; first + 2 < cornerCount; first += 3)
        {
            auto a = vertexAtCorner(first);
            auto b = vertexAtCorner(first + 1);
            auto c = vertexAtCorner(first + 2);

            if (std::max({a, b, c}) >= vertexCount || std::min({a, b, c}) < 0)
                continue;

            for (auto vertex: {a, b, c})
                volume.indices.add(weld(primitive.vertices[vertex].position));
        }
    }
}

bool hasMesh(const Model& model, const Node& node)
{
    return node.meshIndex >= 0 && node.meshIndex < model.meshes.size();
}

CollisionVolume makeCollisionVolume(const Model& model,
                                    int nodeIndex,
                                    const Mat4& world,
                                    const std::string& kind)
{
    const auto& node = model.nodes[nodeIndex];

    auto volume = CollisionVolume {};
    volume.name = node.name;
    volume.kind = kind;
    volume.shape = getCollisionShapeForKind(kind);
    volume.nodeIndex = nodeIndex;
    volume.world = world;
    volume.extras = node.extras;

    auto local = makeEmptyCubeBounds();

    if (hasMesh(model, node))
    {
        const auto& mesh = model.meshes[node.meshIndex];
        local = mesh.bounds;
        addWeldedMeshTriangles(volume, mesh);
    }
    else
    {
        addCubeTriangles(volume, local);
    }

    volume.box = placeBoundsAsOrientedBox(local, world);
    const auto& half = volume.box.halfExtents;
    volume.radius = std::max({half.x, half.y, half.z});
    return volume;
}

bool isCollisionMeshHidden(const Node& node)
{
    return !node.extras.getBool(collisionDrawnExtra).value_or(false);
}

void removeMeshesNoNodeDraws(Model& model, const Vector<int>& hiddenMeshes)
{
    auto drawn = Vector<std::uint8_t> {};
    drawn.resize(model.meshes.size(), 0);

    for (const auto& node: model.nodes)
        if (hasMesh(model, node))
            drawn[node.meshIndex] = 1;

    auto removable = Vector<std::uint8_t> {};
    removable.resize(model.meshes.size(), 0);

    for (auto meshIndex: hiddenMeshes)
        removable[meshIndex] = drawn[meshIndex] == 0 ? 1 : 0;

    auto remapped = Vector<int> {};
    auto kept = Vector<Mesh> {};

    for (int i = 0; i < model.meshes.size(); ++i)
    {
        remapped.add(removable[i] != 0 ? -1 : kept.size());

        if (removable[i] == 0)
            kept.add(std::move(model.meshes[i]));
    }

    model.meshes = std::move(kept);

    auto remapMeshIndex = [&](int& meshIndex)
    {
        if (meshIndex >= 0 && meshIndex < remapped.size())
            meshIndex = remapped[meshIndex];
    };

    for (auto& node: model.nodes)
        remapMeshIndex(node.meshIndex);

    for (auto& chain: model.levelOfDetailChains)
        for (auto& level: chain.levels)
            remapMeshIndex(level.meshIndex);
}

bool isHiddenCollisionNode(const Model& model, int nodeIndex)
{
    if (nodeIndex < 0 || nodeIndex >= model.nodes.size())
        return false;

    const auto& node = model.nodes[nodeIndex];
    return isCollisionNode(node) && isCollisionMeshHidden(node);
}

// A collision volume's coarser stand-ins have nothing left to stand in for,
// so its chain goes, and its levels' meshes with it.
void dropLevelsOfDetailOfHiddenCollision(Model& model, Vector<int>& hiddenMeshes)
{
    auto kept = Vector<LevelOfDetailChain> {};

    for (auto& chain: model.levelOfDetailChains)
    {
        if (!isHiddenCollisionNode(model, chain.nodeIndex))
        {
            kept.add(std::move(chain));
            continue;
        }

        for (const auto& level: chain.levels)
        {
            if (level.nodeIndex < 0 || level.nodeIndex >= model.nodes.size())
                continue;

            auto& levelNode = model.nodes[level.nodeIndex];

            if (hasMesh(model, levelNode))
            {
                hiddenMeshes.add(levelNode.meshIndex);
                levelNode.meshIndex = -1;
            }
        }
    }

    model.levelOfDetailChains = std::move(kept);
}
} // namespace

bool OrientedBox::isAxisAligned(float tolerance) const
{
    return isNearlyAlongAnAxis(rotation * Vec3 {1, 0, 0}, tolerance)
           && isNearlyAlongAnAxis(rotation * Vec3 {0, 1, 0}, tolerance)
           && isNearlyAlongAnAxis(rotation * Vec3 {0, 0, 1}, tolerance);
}

Vec3 OrientedBox::corner(int index) const
{
    auto signs = Vec3 {
        index & 1 ? 1.f : -1.f, index & 2 ? 1.f : -1.f, index & 4 ? 1.f : -1.f};
    return centre + rotation * multiplyComponents(signs, halfExtents);
}

Bounds OrientedBox::axisAlignedBounds() const
{
    auto bounds = Bounds {};

    for (int index = 0; index < 8; ++index)
        bounds.include(corner(index));

    return bounds;
}

CollisionShape getCollisionShapeForKind(std::string_view kind)
{
    auto lower = toLowerCase(kind);

    if (lower == "box")
        return CollisionShape::Box;
    if (lower == "sphere")
        return CollisionShape::Sphere;
    if (lower == "convex" || lower == "convexhull" || lower == "hull")
        return CollisionShape::ConvexHull;
    if (lower == "mesh" || lower == "trianglemesh" || lower == "trimesh")
        return CollisionShape::TriangleMesh;
    return CollisionShape::Custom;
}

bool isCollisionNode(const Node& node)
{
    return node.extras.getString(collisionExtra).has_value();
}

OrientedBox placeBoundsAsOrientedBox(const Bounds& local, const Mat4& world)
{
    auto placement = world.decompose();

    auto box = OrientedBox {};
    box.centre = transformPoint(world, local.centre());
    box.halfExtents =
        absolute(multiplyComponents(local.size() * 0.5f, placement.scale));
    box.rotation = placement.rotation;
    return box;
}

void separateCollisionVolumes(Model& model)
{
    auto hiddenMeshes = Vector<int> {};

    visitSceneNodes(model,
                    [&](int nodeIndex, const Mat4& world)
                    {
                        auto& node = model.nodes[nodeIndex];
                        auto kind = node.extras.getString(collisionExtra);

                        if (!kind)
                            return;

                        model.collisionVolumes.add(
                            makeCollisionVolume(model, nodeIndex, world, *kind));

                        if (hasMesh(model, node) && isCollisionMeshHidden(node))
                        {
                            hiddenMeshes.add(node.meshIndex);
                            node.meshIndex = -1;
                        }
                    });

    std::sort(model.collisionVolumes.begin(),
              model.collisionVolumes.end(),
              [](const CollisionVolume& a, const CollisionVolume& b)
              { return a.nodeIndex < b.nodeIndex; });

    dropLevelsOfDetailOfHiddenCollision(model, hiddenMeshes);

    if (!hiddenMeshes.empty())
        removeMeshesNoNodeDraws(model, hiddenMeshes);
}
} // namespace BlenderSupport
