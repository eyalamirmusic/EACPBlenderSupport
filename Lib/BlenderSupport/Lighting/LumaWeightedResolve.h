#pragma once

#include "../Common.h"

namespace BlenderSupport
{
// A multisampled HDR target is resolved by averaging its samples before the
// tonemap, so an edge between a highlight of 20 and a background of 0.05
// averages to 5, which tonemaps nearly white: bright edges stay as jagged as
// without MSAA. Storing each sample as c / (1 + w luma(c)) makes the average
// one of values already squeezed towards 0..1, close to averaging after the
// tonemap (Karis, "Tone mapping", 2013); expandAfterResolve undoes it on the
// resolved value. w is the exposure, so the squeeze follows what the tonemap
// sees; w 0 stores the radiance unchanged.

// Rec. 709 luma of linear radiance.
float resolveLuma(const Vec3& radiance);

Vec3 compressForResolve(const Vec3& radiance, float weight);

// The inverse of compressForResolve for any value it produced, and so for
// any average of them; a stored value it could not have produced (luma at
// or past 1 / weight) is held to a finite one.
Vec3 expandAfterResolve(const Vec3& stored, float weight);
} // namespace BlenderSupport
