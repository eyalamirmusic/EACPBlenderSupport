#include "InstanceLists.h"

#include <algorithm>

namespace BlenderSupport::Blocks
{
float largestAxisScaleOf(const InstanceTransform& transform)
{
    return std::max({length(transform.model0.xyz()),
                     length(transform.model1.xyz()),
                     length(transform.model2.xyz())});
}

bool isInstanceInFrustum(const Frustum& frustum,
                         const BoundingSphere& meshSphere,
                         const InstanceTransform& transform,
                         float boundingScale)
{
    const auto& c = meshSphere.centre;
    auto centre = transform.model0.xyz() * c.x + transform.model1.xyz() * c.y
                  + transform.model2.xyz() * c.z + transform.model3.xyz();

    return frustum.containsSphere(centre, meshSphere.radius * boundingScale);
}
} // namespace BlenderSupport::Blocks
