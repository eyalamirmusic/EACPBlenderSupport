#pragma once

#include "../GpuModel.h"

#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
// A vertex's GpuInstanceTransform, pulled by a shader's define() from the
// instanceBufferSlot stream, applied in the mesh node's space before the
// node's own matrices. With enabled false (the hasInstances override off)
// every function hands its argument back unchanged.
struct InstanceTransform
{
    GPU::Bool enabled;
    GPU::Float4 model0;
    GPU::Float4 model1;
    GPU::Float4 model2;
    GPU::Float4 model3;
    GPU::Float4 normal0;
    GPU::Float4 normal1;
    GPU::Float4 normal2;

    GPU::Float3 point(const GPU::Float3& p) const
    {
        auto moved =
            (model0 * p.x() + model1 * p.y() + model2 * p.z() + model3).xyz();
        return GPU::select(enabled, moved, p);
    }

    GPU::Float3 direction(const GPU::Float3& d) const
    {
        auto turned = (model0 * d.x() + model1 * d.y() + model2 * d.z()).xyz();
        return GPU::select(enabled, turned, d);
    }

    GPU::Float3 normal(const GPU::Float3& n) const
    {
        auto turned = (normal0 * n.x() + normal1 * n.y() + normal2 * n.z()).xyz();
        return GPU::select(enabled, turned, n);
    }
};

// Called from define() with the hasInstances override and a lambda that
// forwards to the shader's instanceInput.
template <typename PullField>
InstanceTransform pullInstanceTransform(const GPU::Bool& enabled, PullField&& pull)
{
    return {enabled,
            pull(&GpuInstanceTransform::model0),
            pull(&GpuInstanceTransform::model1),
            pull(&GpuInstanceTransform::model2),
            pull(&GpuInstanceTransform::model3),
            pull(&GpuInstanceTransform::normal0),
            pull(&GpuInstanceTransform::normal1),
            pull(&GpuInstanceTransform::normal2)};
}
} // namespace BlenderSupport::Render
