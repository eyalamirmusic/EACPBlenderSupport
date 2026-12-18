#include "ComputeTraceKernels.h"

// The walk SceneBvh::walk makes on the CPU, recorded for the GPU step for
// step, so the two agree hit for hit. Every index read from a stack or a
// record is kept in a var before anything after it writes the stack.
namespace EACPModels::Blocks
{
namespace
{
using namespace eacp::GPU;

constexpr auto smallestComponent = 1e-12f;
constexpr auto smallestDeterminant = 1e-30f;

struct LocalRay
{
    Float3 origin;
    Float3 direction;
    Float3 inverse;
};

struct BoxHit
{
    Bool hit;
    Float entry;
};

struct TriangleHit
{
    Bool hit;
    Float t;
    Float u;
    Float v;
};

Float safeComponent(const Float& value)
{
    auto magnitude = max(abs(value), smallestComponent);
    return select(value < 0.f, -magnitude, magnitude);
}

LocalRay localRay(const Float3& origin, const Float3& direction)
{
    auto safe = float3(safeComponent(direction.x()),
                       safeComponent(direction.y()),
                       safeComponent(direction.z()));
    return {origin, direction, 1.f / safe};
}

Float largestOf(const Float3& value)
{
    return max(max(value.x(), value.y()), value.z());
}

Float smallestOf(const Float3& value)
{
    return min(min(value.x(), value.y()), value.z());
}

BoxHit hitsBox(const Float4& low,
               const Float4& high,
               const LocalRay& ray,
               const Float& tMin,
               const Float& tMax)
{
    auto t0 = (low.xyz() - ray.origin) * ray.inverse;
    auto t1 = (high.xyz() - ray.origin) * ray.inverse;
    auto tNear = max(largestOf(min(t0, t1)), tMin);
    auto tFar = min(smallestOf(max(t0, t1)), tMax);
    return {tNear <= tFar, tNear};
}

TriangleHit intersectTriangle(const Float4& v0,
                              const Float4& edge1,
                              const Float4& edge2,
                              const LocalRay& ray,
                              const Float& tMin,
                              const Float& tMax)
{
    auto e1 = edge1.xyz();
    auto e2 = edge2.xyz();
    auto p = cross(ray.direction, e2);
    auto determinant = dot(e1, p);
    auto usable = abs(determinant) > smallestDeterminant;
    auto inverse = 1.f / select(usable, determinant, 1.f);
    auto s = ray.origin - v0.xyz();
    auto u = dot(s, p) * inverse;
    auto q = cross(s, e1);
    auto v = dot(ray.direction, q) * inverse;
    auto t = dot(e2, q) * inverse;
    auto hit =
        usable && u >= 0.f && v >= 0.f && u + v <= 1.f && t > tMin && t < tMax;
    return {hit, t, u, v};
}

Float3 transformedPoint(const Float4& row0,
                        const Float4& row1,
                        const Float4& row2,
                        const Float3& point)
{
    return float3(dot(row0.xyz(), point) + row0.w(),
                  dot(row1.xyz(), point) + row1.w(),
                  dot(row2.xyz(), point) + row2.w());
}

Float3 transformedDirection(const Float4& row0,
                            const Float4& row1,
                            const Float4& row2,
                            const Float3& direction)
{
    return float3(dot(row0.xyz(), direction),
                  dot(row1.xyz(), direction),
                  dot(row2.xyz(), direction));
}
} // namespace

template <TraceQuery query>
void ComputeTraceKernel<query>::define()
{
    constexpr auto anyHit = query == TraceQuery::AnyHit;

    auto ray = threadId();
    auto originRecord = rays.read4(ray * 2u);
    auto directionRecord = rays.read4(ray * 2u + 1u);
    auto origin = originRecord.xyz();
    auto direction = directionRecord.xyz();
    auto tMin = originRecord.w();
    auto worldRay = localRay(origin, direction);

    auto closest = var(directionRecord.w());
    auto found = var(false);
    auto hitTriangle = var(0u);
    auto hitInstance = var(0u);
    auto hitU = var(0.f);
    auto hitV = var(0.f);

    auto stack = privateArray<UInt, traceStackSize>();
    auto bottomStack = privateArray<UInt, traceStackSize>();
    auto top = var(0u);
    auto bottomTop = var(0u);

    // An any-hit walk stops at the first hit; a closest-hit one runs out.
    auto whileSearching = [&](const Bool& condition)
    {
        if constexpr (anyHit)
            return condition && !found.get();
        else
            return condition;
    };

    auto pushChildren =
        [&](const LocalRay& local, const UInt& first, auto& toStack, auto& toTop)
    {
        auto left = var(first);
        auto right = var(first + 1u);
        auto leftBox = hitsBox(nodes.read4(left.get() * 2u),
                               nodes.read4(left.get() * 2u + 1u),
                               local,
                               tMin,
                               closest.get());
        auto rightBox = hitsBox(nodes.read4(right.get() * 2u),
                                nodes.read4(right.get() * 2u + 1u),
                                local,
                                tMin,
                                closest.get());
        auto hitLeft = var(leftBox.hit);
        auto hitRight = var(rightBox.hit);
        auto leftNearer = var(leftBox.entry <= rightBox.entry);

        auto pushBoth = [&]
        {
            toStack.set(toTop.get(),
                        select(leftNearer.get(), right.get(), left.get()));
            toStack.set(toTop.get() + 1u,
                        select(leftNearer.get(), left.get(), right.get()));
            toTop = toTop.get() + 2u;
        };

        auto pushLeft = [&]
        {
            toStack.set(toTop.get(), left.get());
            toTop = toTop.get() + 1u;
        };

        auto pushRight = [&]
        {
            toStack.set(toTop.get(), right.get());
            toTop = toTop.get() + 1u;
        };

        auto pushOne = [&]
        {
            ifThen(hitLeft.get(), pushLeft);
            ifThen(hitRight.get(), pushRight);
        };

        ifThen(hitLeft.get() && hitRight.get(), pushBoth, pushOne);
    };

    auto testTriangle =
        [&](const UInt& triangle, const LocalRay& local, const UInt& record)
    {
        auto hit = intersectTriangle(triangles.read4(triangle * 3u),
                                     triangles.read4(triangle * 3u + 1u),
                                     triangles.read4(triangle * 3u + 2u),
                                     local,
                                     tMin,
                                     closest.get());

        auto take = [&]
        {
            hitU = hit.u;
            hitV = hit.v;
            hitTriangle = triangle;
            hitInstance = record;
            found = true;
            closest = hit.t;
        };

        ifThen(hit.hit, take);
    };

    auto visitInstance = [&](const UInt& record)
    {
        auto row0 = instances.read4(record * 4u);
        auto row1 = instances.read4(record * 4u + 1u);
        auto row2 = instances.read4(record * 4u + 2u);
        auto meta = instances.read4(record * 4u + 3u);

        auto walkBottomLevel = [&]
        {
            auto local = localRay(transformedPoint(row0, row1, row2, origin),
                                  transformedDirection(row0, row1, row2, direction));
            bottomStack.set(0, toUInt(meta.x()));
            bottomTop = 1u;

            auto step = [&]
            {
                bottomTop = bottomTop.get() - 1u;
                auto node = var(bottomStack[bottomTop.get()]);
                auto first = var(toUInt(nodes.read4(node.get() * 2u).w()));
                auto count = var(toUInt(nodes.read4(node.get() * 2u + 1u).w()));

                auto inner = [&]
                { pushChildren(local, first.get(), bottomStack, bottomTop); };

                auto leaf = [&]
                {
                    auto k = var(0u);
                    auto test = [&]
                    {
                        auto triangle = var(first.get() + k.get());
                        testTriangle(triangle.get(), local, record);
                        k = k.get() + 1u;
                    };
                    loop(whileSearching(k.get() < count.get()), test);
                };

                ifThen(count.get() == 0u, inner, leaf);
            };

            loop(whileSearching(bottomTop.get() > 0u), step);
        };

        ifThen((toUInt(meta.z()) & rayMask) != 0u, walkBottomLevel);
    };

    auto start = [&]
    {
        stack.set(0, topLevelRoot);
        top = 1u;
    };

    ifThen(tMin < closest.get() && topLevelRoot != noTraceRoot, start);

    auto step = [&]
    {
        top = top.get() - 1u;
        auto node = var(stack[top.get()]);
        auto first = var(toUInt(nodes.read4(node.get() * 2u).w()));
        auto count = var(toUInt(nodes.read4(node.get() * 2u + 1u).w()));

        auto inner = [&] { pushChildren(worldRay, first.get(), stack, top); };

        auto leaf = [&]
        {
            auto k = var(0u);
            auto visit = [&]
            {
                auto record = var(first.get() + k.get());
                visitInstance(record.get());
                k = k.get() + 1u;
            };
            loop(whileSearching(k.get() < count.get()), visit);
        };

        ifThen(count.get() == 0u, inner, leaf);
    };

    loop(whileSearching(top.get() > 0u), step);

    if constexpr (anyHit)
    {
        write(results, ray, select(found.get(), constant(0.f), constant(1.f)));
    }
    else
    {
        auto writeHit = [&]
        {
            auto triangle = hitTriangle.get();
            auto record = hitInstance.get();
            auto objectNormal = cross(triangles.read4(triangle * 3u + 1u).xyz(),
                                      triangles.read4(triangle * 3u + 2u).xyz());
            auto normal =
                instances.read4(record * 4u).xyz() * objectNormal.x()
                + instances.read4(record * 4u + 1u).xyz() * objectNormal.y()
                + instances.read4(record * 4u + 2u).xyz() * objectNormal.z();
            write(results, ray * 2u, float4(normalize(normal), closest.get()));
            write(results,
                  ray * 2u + 1u,
                  float4(hitU.get(),
                         hitV.get(),
                         triangles.read4(triangle * 3u).w(),
                         instances.read4(record * 4u + 3u).y()));
        };

        auto writeMiss = [&]
        {
            write(results, ray * 2u, float4(constant(0.f), 0.f, 0.f, -1.f));
            write(results, ray * 2u + 1u, float4(constant(0.f), 0.f, -1.f, -1.f));
        };

        ifThen(found.get(), writeHit, writeMiss);
    }
}

template struct ComputeTraceKernel<TraceQuery::ClosestHit>;
template struct ComputeTraceKernel<TraceQuery::AnyHit>;
} // namespace EACPModels::Blocks
