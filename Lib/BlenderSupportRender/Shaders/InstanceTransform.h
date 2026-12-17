#pragma once

#include <BlenderSupportBlocks/Instances/InstanceTransform.h>

#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
namespace GPU = eacp::GPU;

// The blocks' instance transform behind the hasInstances override, applied in
// the mesh node's space before the node's own matrices. With the override off
// every function hands its argument back unchanged, so one program draws
// instanced and single nodes alike.
struct SwitchableInstanceTransform final
{
    GPU::Float3 point(const GPU::Float3& position) const
    {
        return GPU::select(enabled, transform.point(position), position);
    }

    GPU::Float3 direction(const GPU::Float3& value) const
    {
        return GPU::select(enabled, transform.direction(value), value);
    }

    GPU::Float3 normal(const GPU::Float3& value) const
    {
        return GPU::select(enabled, transform.normal(value), value);
    }

    GPU::Bool enabled;
    Blocks::InstanceTransformValues transform;
};

// Called from define(): declares the hasInstances override, then pulls the
// transform (its normal columns only when asked) from
// Blocks::instanceTransformSlot.
inline SwitchableInstanceTransform
    pullSwitchableInstanceTransform(Blocks::ComposedProgram& program,
                                    bool withNormals = true)
{
    auto enabled = program.overrideConstant<GPU::Bool>("hasInstances", false);
    return {enabled, Blocks::pullInstanceTransform(program, withNormals)};
}
} // namespace BlenderSupport::Render
