#include "SceneBvh.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace EACPModels::Blocks
{
namespace
{
constexpr auto smallestComponent = 1e-12f;
constexpr auto smallestDeterminant = 1e-30f;

Vec3 xyz(const Vec4& value)
{
    return {value.x, value.y, value.z};
}

float safeComponent(float value)
{
    auto magnitude = std::max(std::abs(value), smallestComponent);
    return value < 0.f ? -magnitude : magnitude;
}

struct LocalRay
{
    Vec3 origin;
    Vec3 direction;
    Vec3 inverse;
};

LocalRay localRay(const Vec3& origin, const Vec3& direction)
{
    return {origin,
            direction,
            {1.f / safeComponent(direction.x),
             1.f / safeComponent(direction.y),
             1.f / safeComponent(direction.z)}};
}

bool hitsBox(const Vec4& low,
             const Vec4& high,
             const LocalRay& ray,
             float tMin,
             float tMax,
             float& entry)
{
    auto t0 = (xyz(low) - ray.origin) * ray.inverse;
    auto t1 = (xyz(high) - ray.origin) * ray.inverse;
    auto nearest = min(t0, t1);
    auto furthest = max(t0, t1);
    auto tNear = std::max(std::max(std::max(nearest.x, nearest.y), nearest.z), tMin);
    auto tFar =
        std::min(std::min(std::min(furthest.x, furthest.y), furthest.z), tMax);
    entry = tNear;
    return tNear <= tFar;
}

struct TriangleHit
{
    bool hit = false;
    float t = 0.f;
    float u = 0.f;
    float v = 0.f;
};

TriangleHit intersectTriangle(const Vec4& v0,
                              const Vec4& edge1,
                              const Vec4& edge2,
                              const LocalRay& ray,
                              float tMin,
                              float tMax)
{
    auto e1 = xyz(edge1);
    auto e2 = xyz(edge2);
    auto p = cross(ray.direction, e2);
    auto determinant = eacp::Maths::dot(e1, p);
    auto usable = std::abs(determinant) > smallestDeterminant;
    auto inverse = 1.f / (usable ? determinant : 1.f);
    auto s = ray.origin - xyz(v0);
    auto u = eacp::Maths::dot(s, p) * inverse;
    auto q = cross(s, e1);
    auto v = eacp::Maths::dot(ray.direction, q) * inverse;
    auto t = eacp::Maths::dot(e2, q) * inverse;
    auto hit =
        usable && u >= 0.f && v >= 0.f && u + v <= 1.f && t > tMin && t < tMax;
    return {hit, t, u, v};
}

Vec4 rowOf(const Mat4& matrix, int row)
{
    return {
        matrix.at(0, row), matrix.at(1, row), matrix.at(2, row), matrix.at(3, row)};
}

float transformed(const Vec4& row, const Vec3& value, float w)
{
    return row.x * value.x + row.y * value.y + row.z * value.z + row.w * w;
}

Vector<Bounds> triangleBounds(const TraceMesh& mesh)
{
    auto boxes = Vector<Bounds> {};

    for (int triangle = 0; triangle < mesh.triangleCount(); ++triangle)
    {
        auto box = Bounds {};

        for (int corner = 0; corner < 3; ++corner)
            box.include(mesh.positions[static_cast<int>(
                mesh.indices[triangle * 3 + corner])]);

        boxes.add(box);
    }

    return boxes;
}

bool validMesh(const TraceMesh& mesh)
{
    for (auto index: mesh.indices)
        if (static_cast<int>(index) >= mesh.positions.size())
            return false;

    return mesh.triangleCount() > 0;
}

void writeNode(Vector<Vec4>& records,
               int index,
               const BvhNode& node,
               int childBase,
               int leafBase)
{
    auto first = node.isLeaf() ? leafBase + node.first : childBase + node.first;
    const auto& box = node.bounds;
    records[index * 2] = {
        box.minimum.x, box.minimum.y, box.minimum.z, static_cast<float>(first)};
    records[index * 2 + 1] = {
        box.maximum.x, box.maximum.y, box.maximum.z, static_cast<float>(node.count)};
}
} // namespace

struct SceneBvh::Walk
{
    float closest = 0.f;
    int triangle = -1;
    int instanceRecord = -1;
    float u = 0.f;
    float v = 0.f;
    bool found = false;
};

void SceneBvh::build(const TraceScene& scene)
{
    meshes.clear();
    nodes.clear();
    triangles.clear();
    instances = scene.instances;

    for (const auto& mesh: scene.meshes)
    {
        auto& tree = meshes.create();
        tree.firstNode = nodes.size() / 2;
        tree.firstTriangle = triangles.size() / 3;

        if (!validMesh(mesh))
            continue;

        tree.mesh = mesh;
        auto boxes = triangleBounds(mesh);
        tree.bvh = buildBvh(boxes);
        tree.bounds = tree.bvh.nodes[0].bounds;
        nodes.resize(nodes.size() + tree.bvh.nodes.size() * 2, Vec4 {});
        triangles.resize(triangles.size() + mesh.triangleCount() * 3, Vec4 {});
        packMeshNodes(tree);
        packMeshTriangles(tree);
    }

    placed.clear();

    for (int i = 0; i < instances.size(); ++i)
    {
        auto mesh = instances[i].mesh;

        if (mesh >= 0 && mesh < meshes.size() && !meshes[mesh].bvh.empty())
            placed.add(i);
    }

    auto settings = BvhSettings {};
    settings.maxLeafSize = 1;
    auto boxes = instanceBounds();
    topLevel = buildBvh(boxes, settings);
    topLevelFirstNode = topLevel.empty() ? -1 : nodes.size() / 2;
    packTopLevel();
}

bool SceneBvh::updateInstances(Span<const TraceInstance> updated)
{
    if (static_cast<int>(updated.size()) != instances.size())
        return false;

    for (int i = 0; i < instances.size(); ++i)
        if (updated[i].mesh != instances[i].mesh)
            return false;

    for (int i = 0; i < instances.size(); ++i)
        instances[i] = updated[i];

    refitTopLevel();
    return true;
}

bool SceneBvh::updateMeshPositions(int mesh, Span<const Vec3> positions)
{
    if (mesh < 0 || mesh >= meshes.size())
        return false;

    auto& tree = meshes[mesh];

    if (tree.bvh.empty()
        || static_cast<int>(positions.size()) != tree.mesh.positions.size())
        return false;

    for (int i = 0; i < tree.mesh.positions.size(); ++i)
        tree.mesh.positions[i] = positions[i];

    auto boxes = triangleBounds(tree.mesh);
    refitBvh(tree.bvh, boxes);
    tree.bounds = tree.bvh.nodes[0].bounds;
    packMeshNodes(tree);
    packMeshTriangles(tree);
    refitTopLevel();
    return true;
}

void SceneBvh::refitTopLevel()
{
    auto boxes = instanceBounds();
    refitBvh(topLevel, boxes);
    packTopLevel();
}

int SceneBvh::depth() const
{
    auto deepestMesh = 0;

    for (const auto& tree: meshes)
        deepestMesh = std::max(deepestMesh, tree.bvh.depth());

    return topLevel.depth() + deepestMesh;
}

void SceneBvh::packMeshNodes(const MeshTree& tree)
{
    for (int i = 0; i < tree.bvh.nodes.size(); ++i)
        writeNode(nodes,
                  tree.firstNode + i,
                  tree.bvh.nodes[i],
                  tree.firstNode,
                  tree.firstTriangle);
}

void SceneBvh::packMeshTriangles(const MeshTree& tree)
{
    const auto& mesh = tree.mesh;

    for (int k = 0; k < tree.bvh.order.size(); ++k)
    {
        auto triangle = tree.bvh.order[k];
        auto corner = [&](int c)
        { return mesh.positions[static_cast<int>(mesh.indices[triangle * 3 + c])]; };
        auto v0 = corner(0);
        auto e1 = corner(1) - v0;
        auto e2 = corner(2) - v0;
        auto record = (tree.firstTriangle + k) * 3;
        triangles[record] = {v0.x, v0.y, v0.z, static_cast<float>(triangle)};
        triangles[record + 1] = {e1.x, e1.y, e1.z, 0.f};
        triangles[record + 2] = {e2.x, e2.y, e2.z, 0.f};
    }
}

void SceneBvh::packTopLevel()
{
    instanceData.clear();

    if (topLevel.empty())
        return;

    nodes.resize((topLevelFirstNode + topLevel.nodes.size()) * 2, Vec4 {});

    for (int i = 0; i < topLevel.nodes.size(); ++i)
        writeNode(
            nodes, topLevelFirstNode + i, topLevel.nodes[i], topLevelFirstNode, 0);

    for (auto entry: topLevel.order)
    {
        const auto& instance = instances[placed[entry]];
        auto toObject = instance.transform.inverted();

        for (int row = 0; row < 3; ++row)
            instanceData.add(rowOf(toObject, row));

        instanceData.add({static_cast<float>(meshes[instance.mesh].firstNode),
                          static_cast<float>(instance.id),
                          static_cast<float>(instance.mask),
                          static_cast<float>(instance.mesh)});
    }
}

Vector<Bounds> SceneBvh::instanceBounds() const
{
    auto boxes = Vector<Bounds> {};

    for (auto index: placed)
    {
        const auto& instance = instances[index];
        boxes.add(meshes[instance.mesh].bounds.transformed(instance.transform));
    }

    return boxes;
}

template <bool anyHit>
void SceneBvh::walk(const TraceRay& ray,
                    const TraceOptions& options,
                    Walk& state) const
{
    state.closest = ray.tMax;

    if (topLevelFirstNode < 0 || !(ray.tMin < ray.tMax))
        return;

    auto finished = [&] { return anyHit && state.found; };
    auto world = localRay(ray.origin, ray.direction);

    auto pushChildren = [&](const LocalRay& local, int first, auto& stack, int& top)
    {
        auto left = first;
        auto right = first + 1;
        auto entryLeft = 0.f;
        auto entryRight = 0.f;
        auto hitLeft = hitsBox(nodes[left * 2],
                               nodes[left * 2 + 1],
                               local,
                               ray.tMin,
                               state.closest,
                               entryLeft);
        auto hitRight = hitsBox(nodes[right * 2],
                                nodes[right * 2 + 1],
                                local,
                                ray.tMin,
                                state.closest,
                                entryRight);

        if (hitLeft && hitRight)
        {
            auto leftNearer = entryLeft <= entryRight;
            stack[top] = leftNearer ? right : left;
            stack[top + 1] = leftNearer ? left : right;
            top += 2;
        }
        else if (hitLeft)
            stack[top++] = left;
        else if (hitRight)
            stack[top++] = right;
    };

    auto visitInstance = [&](int record)
    {
        auto row0 = instanceData[record * 4];
        auto row1 = instanceData[record * 4 + 1];
        auto row2 = instanceData[record * 4 + 2];
        auto meta = instanceData[record * 4 + 3];

        if ((static_cast<std::uint32_t>(meta.z) & options.mask) == 0u)
            return;

        auto origin = Vec3 {transformed(row0, ray.origin, 1.f),
                            transformed(row1, ray.origin, 1.f),
                            transformed(row2, ray.origin, 1.f)};
        auto direction = Vec3 {transformed(row0, ray.direction, 0.f),
                               transformed(row1, ray.direction, 0.f),
                               transformed(row2, ray.direction, 0.f)};
        auto local = localRay(origin, direction);
        auto stack = std::array<int, traceStackSize> {};
        auto top = 0;
        stack[top++] = static_cast<int>(meta.x);

        while (top > 0 && !finished())
        {
            auto node = stack[--top];
            auto low = nodes[node * 2];
            auto high = nodes[node * 2 + 1];
            auto count = static_cast<int>(high.w);
            auto first = static_cast<int>(low.w);

            if (count == 0)
            {
                pushChildren(local, first, stack, top);
                continue;
            }

            for (int k = 0; k < count && !finished(); ++k)
            {
                auto triangle = first + k;
                auto hit = intersectTriangle(triangles[triangle * 3],
                                             triangles[triangle * 3 + 1],
                                             triangles[triangle * 3 + 2],
                                             local,
                                             ray.tMin,
                                             state.closest);

                if (hit.hit)
                {
                    state.closest = hit.t;
                    state.triangle = triangle;
                    state.instanceRecord = record;
                    state.u = hit.u;
                    state.v = hit.v;
                    state.found = true;
                }
            }
        }
    };

    auto stack = std::array<int, traceStackSize> {};
    auto top = 0;
    stack[top++] = topLevelFirstNode;

    while (top > 0 && !finished())
    {
        auto node = stack[--top];
        auto low = nodes[node * 2];
        auto high = nodes[node * 2 + 1];
        auto count = static_cast<int>(high.w);
        auto first = static_cast<int>(low.w);

        if (count == 0)
        {
            pushChildren(world, first, stack, top);
            continue;
        }

        for (int k = 0; k < count && !finished(); ++k)
            visitInstance(first + k);
    }
}

TraceHit SceneBvh::traceClosest(const TraceRay& ray,
                                const TraceOptions& options) const
{
    auto state = Walk {};
    walk<false>(ray, options, state);

    if (!state.found)
        return {};

    auto record = state.instanceRecord * 4;
    auto objectNormal = cross(xyz(triangles[state.triangle * 3 + 1]),
                              xyz(triangles[state.triangle * 3 + 2]));
    auto normal = xyz(instanceData[record]) * objectNormal.x
                  + xyz(instanceData[record + 1]) * objectNormal.y
                  + xyz(instanceData[record + 2]) * objectNormal.z;

    auto hit = TraceHit {};
    hit.normal = normalize(normal);
    hit.distance = state.closest;
    hit.u = state.u;
    hit.v = state.v;
    hit.triangle = triangles[state.triangle * 3].w;
    hit.instance = instanceData[record + 3].y;
    return hit;
}

bool SceneBvh::traceAny(const TraceRay& ray, const TraceOptions& options) const
{
    auto state = Walk {};
    walk<true>(ray, options, state);
    return state.found;
}
} // namespace EACPModels::Blocks
