#pragma once

#include "../Model/Texture.h"

#include <cmath>

namespace BlenderSupport
{
// KHR_texture_transform as the two rows of the 3x3 matrix
// translation * rotation * scale, applied to (u, v, 1). The rotation follows
// the Khronos glTF-Sample-Renderer: u' = cos * u + sin * v, v' = -sin * u + cos * v.
struct UvTransform
{
    Vec3 row0 {1, 0, 0};
    Vec3 row1 {0, 1, 0};

    Vec2 apply(const Vec2& uv) const
    {
        return {row0.x * uv.x + row0.y * uv.y + row0.z,
                row1.x * uv.x + row1.y * uv.y + row1.z};
    }
};

inline UvTransform uvTransformOf(const TextureTransform& transform)
{
    auto cosine = std::cos(transform.rotation);
    auto sine = std::sin(transform.rotation);
    const auto& scale = transform.scale;
    const auto& offset = transform.offset;

    auto result = UvTransform {};
    result.row0 = {cosine * scale.x, sine * scale.y, offset.x};
    result.row1 = {-sine * scale.x, cosine * scale.y, offset.y};
    return result;
}
} // namespace BlenderSupport
