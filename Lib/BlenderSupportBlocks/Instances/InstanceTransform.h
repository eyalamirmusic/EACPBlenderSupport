#pragma once

#include "../Program/ComposedProgram.h"

#include <BlenderSupport/Maths/NormalMatrix.h>

// Every instanced draw reads its instances from two streams: the transforms
// at instanceTransformSlot, which every block (the shadow caster among them)
// understands, and the game's own per-instance struct at
// instanceAttributesSlot, which only the game's shaders read. A shadow pass
// therefore uploads and binds transforms alone.
namespace BlenderSupport::Blocks
{
inline constexpr auto instanceTransformSlot = 1;
inline constexpr auto instanceAttributesSlot = 2;

// A model matrix and the matrix for its normals, as columns, since a vertex
// attribute cannot be a matrix: 112 bytes an instance.
struct InstanceTransform final
{
    static InstanceTransform from(const Mat4& model)
    {
        auto normals = normalMatrixFor(model);
        return {model.column(0),
                model.column(1),
                model.column(2),
                model.column(3),
                normals.column(0),
                normals.column(1),
                normals.column(2)};
    }

    Mat4 modelMatrix() const
    {
        auto matrix = Mat4 {};
        matrix.setColumn(0, model0);
        matrix.setColumn(1, model1);
        matrix.setColumn(2, model2);
        matrix.setColumn(3, model3);
        return matrix;
    }

    Vec4 model0;
    Vec4 model1;
    Vec4 model2;
    Vec4 model3;
    Vec4 normal0;
    Vec4 normal1;
    Vec4 normal2;
};

static_assert(sizeof(InstanceTransform) == 112);

// The transform as define() reads it.
struct InstanceTransformValues final
{
    GPU::Float3 point(const GPU::Float3& position) const
    {
        return (model0 * position.x() + model1 * position.y() + model2 * position.z()
                + model3)
            .xyz();
    }

    GPU::Float3 direction(const GPU::Float3& value) const
    {
        return (model0 * value.x() + model1 * value.y() + model2 * value.z()).xyz();
    }

    GPU::Float3 normal(const GPU::Float3& value) const
    {
        return (normal0 * value.x() + normal1 * value.y() + normal2 * value.z())
            .xyz();
    }

    GPU::Float4 model0;
    GPU::Float4 model1;
    GPU::Float4 model2;
    GPU::Float4 model3;
    GPU::Float4 normal0;
    GPU::Float4 normal1;
    GPU::Float4 normal2;
};

// Called from define(). Pulls the normal columns only when asked, so a
// program that never reads them (a depth-only caster) declares no attributes
// it does not use.
inline InstanceTransformValues pullInstanceTransform(ComposedProgram& program,
                                                     bool withNormals = true)
{
    auto pull = [&](auto field)
    { return program.instanceInput(field, instanceTransformSlot); };

    auto values = InstanceTransformValues {pull(&InstanceTransform::model0),
                                           pull(&InstanceTransform::model1),
                                           pull(&InstanceTransform::model2),
                                           pull(&InstanceTransform::model3),
                                           {},
                                           {},
                                           {}};

    if (withNormals)
    {
        values.normal0 = pull(&InstanceTransform::normal0);
        values.normal1 = pull(&InstanceTransform::normal1);
        values.normal2 = pull(&InstanceTransform::normal2);
    }

    return values;
}
} // namespace BlenderSupport::Blocks
