#pragma once

#include <EACPModelsBlocks/Trace/Trace.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

// Scenes and rays the trace tests share, and a brute-force tracer that walks
// every triangle of every instance in world space, in double precision: the
// reference the tracer is checked against on the device.
namespace TraceScenes
{
using namespace EACPModels;
using namespace EACPModels::Blocks;

inline void addTriangle(TraceMesh& mesh, const Vec3& a, const Vec3& b, const Vec3& c)
{
    auto first = static_cast<std::uint32_t>(mesh.positions.size());
    mesh.positions.add(a);
    mesh.positions.add(b);
    mesh.positions.add(c);
    mesh.indices.add(first);
    mesh.indices.add(first + 1);
    mesh.indices.add(first + 2);
}

inline void addQuad(
    TraceMesh& mesh, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d)
{
    addTriangle(mesh, a, b, c);
    addTriangle(mesh, a, c, d);
}

// A cube from -0.5 to 0.5, wound counter-clockwise seen from outside.
inline TraceMesh boxMesh()
{
    auto mesh = TraceMesh {};
    auto p = [](float x, float y, float z) { return Vec3 {x, y, z}; };
    auto h = 0.5f;
    addQuad(mesh, p(-h, -h, h), p(h, -h, h), p(h, h, h), p(-h, h, h));
    addQuad(mesh, p(h, -h, -h), p(-h, -h, -h), p(-h, h, -h), p(h, h, -h));
    addQuad(mesh, p(h, -h, h), p(h, -h, -h), p(h, h, -h), p(h, h, h));
    addQuad(mesh, p(-h, -h, -h), p(-h, -h, h), p(-h, h, h), p(-h, h, -h));
    addQuad(mesh, p(-h, h, h), p(h, h, h), p(h, h, -h), p(-h, h, -h));
    addQuad(mesh, p(-h, -h, -h), p(h, -h, -h), p(h, -h, h), p(-h, -h, h));
    return mesh;
}

// A square at y = 0 facing up, size wide.
inline TraceMesh groundMesh(float size)
{
    auto mesh = TraceMesh {};
    auto h = size * 0.5f;
    addQuad(mesh, {-h, 0.f, h}, {h, 0.f, h}, {h, 0.f, -h}, {-h, 0.f, -h});
    return mesh;
}

// A unit-radius sphere of shared vertices.
inline TraceMesh sphereMesh(int rings, int segments)
{
    auto mesh = TraceMesh {};
    auto pi = std::numbers::pi_v<float>;

    for (int ring = 0; ring <= rings; ++ring)
        for (int segment = 0; segment <= segments; ++segment)
        {
            auto theta = pi * static_cast<float>(ring) / static_cast<float>(rings);
            auto phi = 2.f * pi * static_cast<float>(segment)
                       / static_cast<float>(segments);
            mesh.positions.add({std::sin(theta) * std::cos(phi),
                                std::cos(theta),
                                -std::sin(theta) * std::sin(phi)});
        }

    auto at = [&](int ring, int segment)
    { return static_cast<std::uint32_t>(ring * (segments + 1) + segment); };

    for (int ring = 0; ring < rings; ++ring)
        for (int segment = 0; segment < segments; ++segment)
        {
            mesh.indices.add({at(ring, segment),
                              at(ring + 1, segment),
                              at(ring + 1, segment + 1)});
            mesh.indices.add({at(ring, segment),
                              at(ring + 1, segment + 1),
                              at(ring, segment + 1)});
        }

    return mesh;
}

inline float uniform(std::mt19937& random, float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(random);
}

inline Vec3 randomPoint(std::mt19937& random, float extent)
{
    return {uniform(random, -extent, extent),
            uniform(random, -extent, extent),
            uniform(random, -extent, extent)};
}

// count small triangles scattered through a cube of the given half-size.
inline TraceMesh triangleSoup(std::mt19937& random, int count, float extent)
{
    auto mesh = TraceMesh {};

    for (int i = 0; i < count; ++i)
    {
        auto centre = randomPoint(random, extent);
        addTriangle(mesh,
                    centre + randomPoint(random, 0.2f),
                    centre + randomPoint(random, 0.2f),
                    centre + randomPoint(random, 0.2f));
    }

    return mesh;
}

inline Mat4 placement(const Vec3& offset, float yaw, float pitch, const Vec3& scale)
{
    return Mat4::translation(offset) * Mat4::rotationY(yaw) * Mat4::rotationX(pitch)
           * Mat4::scale(scale);
}

// Meshes of every kind, placed by rotations, translations and non-uniform
// scales, with ids from 100 and masks 1, 2 and 4 in turn.
inline TraceScene mixedScene(std::uint32_t seed = 7)
{
    auto random = std::mt19937 {seed};
    auto scene = TraceScene {};
    scene.meshes.add(triangleSoup(random, 300, 1.f));
    scene.meshes.add(boxMesh());
    scene.meshes.add(sphereMesh(12, 18));
    scene.meshes.add(groundMesh(8.f));

    auto place = [&](int mesh, const Mat4& transform)
    {
        auto index = scene.instances.size();
        auto instance = TraceInstance {};
        instance.mesh = mesh;
        instance.transform = transform;
        instance.id = 100u + static_cast<std::uint32_t>(index);
        instance.mask = 1u << (index % 3);
        scene.instances.add(instance);
    };

    place(3, Mat4::translation({0.f, -1.5f, 0.f}));
    place(0, placement({-1.2f, 0.2f, 0.3f}, 0.4f, 0.1f, {1.f, 0.7f, 1.2f}));
    place(0, placement({1.3f, -0.2f, -0.8f}, 1.9f, -0.3f, {0.6f, 0.6f, 0.6f}));
    place(1, placement({0.4f, -0.9f, 1.1f}, 0.7f, 0.f, {1.2f, 0.4f, 0.8f}));
    place(1, placement({-0.6f, 1.1f, -1.2f}, 2.4f, 0.6f, {0.5f, 1.4f, 0.5f}));
    place(2, placement({1.5f, 0.9f, 1.0f}, 0.f, 0.f, {0.6f, 0.6f, 0.6f}));
    place(2, placement({-1.6f, -0.6f, -1.4f}, 0.3f, 1.2f, {0.3f, 0.8f, 0.5f}));
    place(1, placement({0.f, 0.f, 0.f}, 0.f, 0.f, {0.3f, 0.3f, 0.3f}));
    return scene;
}

// Rays from a shell around the scene toward points inside it, with every
// fourth starting inside and every fifth stopping short.
inline Vector<TraceRay> randomRays(int count, std::uint32_t seed = 11)
{
    auto random = std::mt19937 {seed};
    auto rays = Vector<TraceRay> {};

    for (int i = 0; i < count; ++i)
    {
        auto ray = TraceRay {};
        ray.origin = i % 4 == 0 ? randomPoint(random, 2.f)
                                : normalize(randomPoint(random, 1.f)) * 6.f;
        ray.direction = randomPoint(random, 1.5f) - ray.origin;
        ray.tMin = 0.f;
        ray.tMax = i % 5 == 0 ? uniform(random, 0.2f, 1.f) : 1e30f;
        rays.add(ray);
    }

    return rays;
}

struct DVec3
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

inline DVec3 toDouble(const Vec3& value)
{
    return {value.x, value.y, value.z};
}

inline DVec3 minus(const DVec3& a, const DVec3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline DVec3 crossOf(const DVec3& a, const DVec3& b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline double dotOf(const DVec3& a, const DVec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// The triangle's geometric normal in world space, as TraceHit holds it: the
// object-space winding normal through the inverse transpose, normalised.
inline Vec3 worldNormalOf(const Mat4& transform, const DVec3& objectNormal)
{
    auto toObject = transform.inverted();
    auto component = [&](int c)
    {
        return toObject.at(c, 0) * objectNormal.x
               + toObject.at(c, 1) * objectNormal.y
               + toObject.at(c, 2) * objectNormal.z;
    };
    auto normal = DVec3 {component(0), component(1), component(2)};
    auto size = std::sqrt(dotOf(normal, normal));
    return {static_cast<float>(normal.x / size),
            static_cast<float>(normal.y / size),
            static_cast<float>(normal.z / size)};
}

// The closest hit along a ray, in TraceHit's encoding: every triangle of
// every instance the mask lets through, intersected in world space in double
// precision. A ray with tMax <= tMin misses.
inline TraceHit bruteForceClosest(const TraceScene& scene,
                                  const TraceRay& ray,
                                  std::uint32_t mask = maxTraceMask)
{
    auto best = TraceHit {};
    auto closest = static_cast<double>(ray.tMax);
    auto origin = toDouble(ray.origin);
    auto direction = toDouble(ray.direction);

    if (!(ray.tMin < ray.tMax))
        return best;

    for (const auto& instance: scene.instances)
    {
        if ((instance.mask & mask) == 0u)
            continue;

        const auto& mesh = scene.meshes[instance.mesh];

        for (int triangle = 0; triangle < mesh.triangleCount(); ++triangle)
        {
            auto objectCorner = [&](int c)
            {
                auto index = static_cast<int>(mesh.indices[triangle * 3 + c]);
                return mesh.positions[index];
            };
            auto corner = [&](int c)
            {
                return toDouble(transformPoint(instance.transform, objectCorner(c)));
            };
            auto v0 = corner(0);
            auto e1 = minus(corner(1), v0);
            auto e2 = minus(corner(2), v0);
            auto p = crossOf(direction, e2);
            auto determinant = dotOf(e1, p);

            if (std::abs(determinant) < 1e-18)
                continue;

            auto inverse = 1.0 / determinant;
            auto s = minus(origin, v0);
            auto u = dotOf(s, p) * inverse;
            auto q = crossOf(s, e1);
            auto v = dotOf(direction, q) * inverse;
            auto t = dotOf(e2, q) * inverse;

            if (u < 0.0 || v < 0.0 || u + v > 1.0 || t <= ray.tMin || t >= closest)
                continue;

            auto o0 = toDouble(objectCorner(0));
            auto objectNormal = crossOf(minus(toDouble(objectCorner(1)), o0),
                                        minus(toDouble(objectCorner(2)), o0));
            closest = t;
            best.normal = worldNormalOf(instance.transform, objectNormal);
            best.distance = static_cast<float>(t);
            best.u = static_cast<float>(u);
            best.v = static_cast<float>(v);
            best.triangle = static_cast<float>(triangle);
            best.instance = static_cast<float>(instance.id);
        }
    }

    return best;
}

// What an any-hit query writes for the ray: 1 when nothing the mask lets
// through is in the way, 0 when something is.
inline float bruteForceVisibility(const TraceScene& scene,
                                  const TraceRay& ray,
                                  std::uint32_t mask = maxTraceMask)
{
    return bruteForceClosest(scene, ray, mask).isHit() ? 0.f : 1.f;
}
} // namespace TraceScenes
