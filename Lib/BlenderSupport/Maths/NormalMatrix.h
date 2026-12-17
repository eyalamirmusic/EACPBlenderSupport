#pragma once

#include "../Common.h"

#include <cmath>

namespace BlenderSupport
{
// What carries normals for a world matrix: its inverse transpose, or the
// identity for a degenerate (zero-volume) one, as the renderer draws them.
inline Mat4 normalMatrixFor(const Mat4& worldMatrix)
{
    if (std::abs(worldMatrix.linearDeterminant()) < 1e-8f)
        return Mat4 {};

    return worldMatrix.inverted().transposed();
}

// Whether a matrix mirrors, flipping triangle winding and so the face to cull.
inline bool isMirroring(const Mat4& matrix)
{
    return matrix.linearDeterminant() < 0.f;
}
} // namespace BlenderSupport
