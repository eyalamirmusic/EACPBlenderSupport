#include "OrbitControls.h"

#include <algorithm>
#include <cmath>

namespace BlenderSupport::Render
{
bool isReframeClick(const Graphics::MouseEvent& event)
{
    return event.button == Graphics::MouseButton::Left && event.clickCount >= 2;
}

bool isPanDrag(const Graphics::MouseEvent& event)
{
    return event.button == Graphics::MouseButton::Middle
           || event.button == Graphics::MouseButton::Right
           || (event.button == Graphics::MouseButton::Left && event.modifiers.shift);
}

bool dragOrbitCamera(OrbitCamera& camera,
                     const Graphics::MouseEvent& event,
                     float viewportHeight)
{
    if (isPanDrag(event))
    {
        camera.pan(event.delta.x, event.delta.y, std::max(1.f, viewportHeight));
        return true;
    }

    if (event.button == Graphics::MouseButton::Left)
    {
        camera.orbit(event.delta.x, event.delta.y);
        return true;
    }

    return false;
}

float wheelDollyFactor(const Graphics::MouseEvent& event)
{
    auto step =
        event.preciseScrolling ? event.delta.y * 0.01f : event.delta.y * 0.1f;
    return std::exp(-step);
}

bool wheelOrbitCamera(OrbitCamera& camera, const Graphics::MouseEvent& event)
{
    camera.dolly(wheelDollyFactor(event));
    return true;
}

bool magnifyOrbitCamera(OrbitCamera& camera, const Graphics::MouseEvent& event)
{
    if (event.magnifyScale <= 0.f)
        return false;

    camera.dolly(1.f / event.magnifyScale);
    return true;
}

int digitKeyIndex(std::uint16_t keyCode)
{
    constexpr Array<std::uint16_t, 9> digits {Graphics::KeyCode::Num1,
                                              Graphics::KeyCode::Num2,
                                              Graphics::KeyCode::Num3,
                                              Graphics::KeyCode::Num4,
                                              Graphics::KeyCode::Num5,
                                              Graphics::KeyCode::Num6,
                                              Graphics::KeyCode::Num7,
                                              Graphics::KeyCode::Num8,
                                              Graphics::KeyCode::Num9};

    for (int i = 0; i < static_cast<int>(digits.size()); ++i)
        if (digits[i] == keyCode)
            return i;

    return -1;
}
} // namespace BlenderSupport::Render
