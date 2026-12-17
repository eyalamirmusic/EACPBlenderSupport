#include "NeutralEnvironment.h"
#include "Directions.h"

#include <algorithm>
#include <cmath>

namespace BlenderSupport
{
namespace
{
float smoothStep(float edge0, float edge1, float value)
{
    auto t = std::clamp((value - edge0) / (edge1 - edge0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

float softBox(const Vec3& direction,
              const Vec3& centre,
              float innerCos,
              float outerCos)
{
    return smoothStep(outerCos, innerCos, dot(direction, normalize(centre)));
}

float studioRadiance(const Vec3& direction)
{
    auto up = direction.y;
    auto sky = 0.55f + 0.35f * std::max(up, 0.f);
    auto floor = 0.16f + 0.06f * std::max(-up, 0.f);
    auto horizonBlend = smoothStep(-0.08f, 0.08f, up);
    auto base = floor + (sky - floor) * horizonBlend;

    auto key = 6.f * softBox(direction, {0.6f, 0.65f, 0.75f}, 0.97f, 0.93f);
    auto fill = 1.5f * softBox(direction, {-0.7f, 0.4f, -0.6f}, 0.95f, 0.88f);
    return base + key + fill;
}
} // namespace

HdrImage makeNeutralEnvironment(int height)
{
    auto rows = std::max(height, 2);
    auto image = HdrImage::filled(rows * 2, rows, {});

    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x)
        {
            auto uv = Vec2 {(static_cast<float>(x) + 0.5f) / image.width,
                            (static_cast<float>(y) + 0.5f) / image.height};
            auto value = studioRadiance(equirectDirection(uv));
            image.set(x, y, {value, value, value});
        }

    return image;
}

HdrImage makeWhiteFurnaceEnvironment()
{
    return HdrImage::filled(64, 32, {1.f, 1.f, 1.f});
}

Vector<NamedEnvironment> builtInEnvironments()
{
    auto environments = Vector<NamedEnvironment> {};
    environments.add(NamedEnvironment {"Studio", makeNeutralEnvironment()});
    environments.add(
        NamedEnvironment {"White furnace", makeWhiteFurnaceEnvironment()});
    return environments;
}
} // namespace BlenderSupport
