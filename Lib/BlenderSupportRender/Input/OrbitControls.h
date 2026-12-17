#pragma once

#include "../OrbitCamera.h"

#include <eacp/Graphics/Graphics/Keyboard.h>
#include <eacp/Graphics/View/View.h>

#include <cstdint>

namespace BlenderSupport::Render
{
namespace Graphics = eacp::Graphics;

// The mouse and trackpad conventions the demos share for an OrbitCamera: a
// left drag orbits; a middle or right drag, or a shift-left drag, pans; the
// wheel and a pinch dolly; a left double click reframes. Each returns whether
// the camera moved, so a view knows to repaint.

bool isReframeClick(const Graphics::MouseEvent& event);
bool isPanDrag(const Graphics::MouseEvent& event);

// Orbits or pans by the drag's delta; viewportHeight is the view's height in
// the same points, which makes a pan follow the pointer.
bool dragOrbitCamera(OrbitCamera& camera,
                     const Graphics::MouseEvent& event,
                     float viewportHeight);

// What one wheel event multiplies the distance by: a precise (trackpad)
// delta is in points, a notched wheel's in lines.
float wheelDollyFactor(const Graphics::MouseEvent& event);

bool wheelOrbitCamera(OrbitCamera& camera, const Graphics::MouseEvent& event);
bool magnifyOrbitCamera(OrbitCamera& camera, const Graphics::MouseEvent& event);

// 0 for the 1 key through 8 for the 9 key, -1 for any other key: picking a
// clip, a light or a scene by number.
int digitKeyIndex(std::uint16_t keyCode);
} // namespace BlenderSupport::Render
