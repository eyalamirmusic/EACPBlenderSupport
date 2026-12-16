#pragma once

#include <eacp/Core/Maths/Mat4.h>

#include <limits>

namespace BlenderSupport
{
struct Bounds
{
    using Vec3 = eacp::Maths::Vec3;

    static constexpr float limit = std::numeric_limits<float>::max();

    Vec3 minimum {limit, limit, limit};
    Vec3 maximum {-limit, -limit, -limit};

    bool operator==(const Bounds&) const = default;

    bool empty() const
    {
        return minimum.x > maximum.x || minimum.y > maximum.y ||
               minimum.z > maximum.z;
    }

    void include(const Vec3& point)
    {
        minimum = eacp::Maths::min(minimum, point);
        maximum = eacp::Maths::max(maximum, point);
    }

    void include(const Bounds& other)
    {
        if (!other.empty())
        {
            include(other.minimum);
            include(other.maximum);
        }
    }

    Vec3 centre() const
    {
        return empty() ? Vec3{} : minimum * 0.5f + maximum * 0.5f;
    }

    Vec3 size() const
    {
        return empty() ? Vec3{} : maximum - minimum;
    }

    Bounds transformed(const eacp::Maths::Mat4& matrix) const
    {
        Bounds result;
        if (empty())
            return result;

        for (int corner = 0; corner < 8; ++corner)
        {
            Vec3 point {corner & 1 ? maximum.x : minimum.x,
                        corner & 2 ? maximum.y : minimum.y,
                        corner & 4 ? maximum.z : minimum.z};
            result.include(eacp::Maths::transformPoint(matrix, point));
        }
        return result;
    }
};
} // namespace BlenderSupport
