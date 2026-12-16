#pragma once

#include <BlenderSupport/Lighting/SphericalHarmonics.h>
#include <eacp/GPU/GPU.h>

namespace BlenderSupport::Render
{
// The shader half of IrradianceSH::evaluate: diffuse light for an albedo of
// one at a unit normal, from the nine coefficients EnvironmentLighting hands
// over, in IrradianceSH's order.
inline eacp::GPU::Float3
    evaluateIrradianceSH(const Array<eacp::GPU::Float4, shCoefficientCount>& sh,
                         const eacp::GPU::Float3& n)
{
    auto x = n.x();
    auto y = n.y();
    auto z = n.z();

    return sh[0].xyz() + sh[1].xyz() * y + sh[2].xyz() * z + sh[3].xyz() * x
           + sh[4].xyz() * (x * y) + sh[5].xyz() * (y * z)
           + sh[6].xyz() * (3.f * z * z - 1.f) + sh[7].xyz() * (x * z)
           + sh[8].xyz() * (x * x - y * y);
}
} // namespace BlenderSupport::Render
