#pragma once

#include "../Common.h"

namespace BlenderSupport::Blocks
{
struct BoundingSphere final
{
    bool operator==(const BoundingSphere&) const = default;

    Vec3 centre;
    float radius = 0.f;
};

// The smallest sphere around a box, and the sphere a matrix moves one to: its
// centre transformed and its radius grown by the matrix's largest axis scale,
// so it still holds the shape under any rotation and non-uniform scale.
BoundingSphere boundingSphereOf(const Bounds& bounds);
float largestAxisScale(const Mat4& matrix);
BoundingSphere transformedSphere(const BoundingSphere& sphere, const Mat4& matrix);

enum class FrustumPlanes
{
    // Left, right, bottom and top: a perspective's cone or an orthographic's
    // infinite box along its view. What a shadow map culls with, since a
    // caster between the light and the near plane still casts.
    Sides,
    // The sides plus near and far.
    SidesNearAndFar
};

// A view-projection's clip volume as planes facing inward, eacp's [0, 1]
// depth. Spheres and boxes are tested against the planes, which is exact for
// a sphere but conservative for a box: it may keep one just outside a corner,
// and never drops one that is visible.
class Frustum final
{
public:
    Frustum() = default;

    static Frustum fromViewProjection(const Mat4& viewProjection,
                                      FrustumPlanes planes = FrustumPlanes::Sides);

    bool containsSphere(const Vec3& centre, float radius) const;
    bool containsSphere(const BoundingSphere& sphere) const;
    bool containsBox(const Bounds& bounds) const;

    int getNumPlanes() const { return numPlanes; }
    const Vec4& getPlane(int index) const { return planes[index]; }

private:
    Array<Vec4, 6> planes {};
    int numPlanes = 0;
};
} // namespace BlenderSupport::Blocks
