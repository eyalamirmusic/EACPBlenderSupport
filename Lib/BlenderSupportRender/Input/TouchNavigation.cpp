#include "TouchNavigation.h"

#include <algorithm>

namespace BlenderSupport::Render
{
namespace
{
Graphics::MouseEvent mouseFromTouch(Graphics::MouseEventType type,
                                    Graphics::MouseButton button,
                                    const Graphics::TouchEvent& touch)
{
    auto event = Graphics::MouseEvent {};
    event.type = type;
    event.button = button;
    event.pos = touch.pos;
    event.downPos = touch.downPos;
    event.timestamp = touch.timestamp;
    event.fromTouch = true;
    return event;
}

Graphics::Point midpoint(Graphics::Point a, Graphics::Point b)
{
    return {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
}
} // namespace

MouseGestureTarget mouseGestureTargetFor(Graphics::View& view)
{
    auto target = MouseGestureTarget {};
    target.mouseDown = [&view](const Graphics::MouseEvent& e) { view.mouseDown(e); };
    target.mouseDragged = [&view](const Graphics::MouseEvent& e)
    { view.mouseDragged(e); };
    target.mouseUp = [&view](const Graphics::MouseEvent& e) { view.mouseUp(e); };
    target.mouseMagnify = [&view](const Graphics::MouseEvent& e)
    { view.mouseMagnify(e); };
    return target;
}

TouchNavigation::TouchNavigation(Graphics::View& viewToDrive)
    : TouchNavigation(mouseGestureTargetFor(viewToDrive))
{
}

TouchNavigation::TouchNavigation(MouseGestureTarget targetToDrive)
    : target(std::move(targetToDrive))
{
}

int TouchNavigation::fingerCount() const
{
    return static_cast<int>(fingers.size());
}

TouchNavigation::Finger* TouchNavigation::findFinger(int id)
{
    auto found =
        std::find_if(fingers.begin(),
                     fingers.end(),
                     [id](const Finger& finger) { return finger.id == id; });

    return found == fingers.end() ? nullptr : &*found;
}

void TouchNavigation::touchBegan(const Graphics::TouchEvent& event)
{
    fingers.add({event.id, event.pos});

    if (fingers.size() == 1)
    {
        auto down = mouseFromTouch(
            Graphics::MouseEventType::Down, Graphics::MouseButton::Left, event);
        down.clickCount = event.tapCount;
        target.mouseDown(down);
    }
}

void TouchNavigation::touchMoved(const Graphics::TouchEvent& event)
{
    auto* finger = findFinger(event.id);

    if (finger == nullptr)
        return;

    auto previousFirst = fingers[0].pos;
    auto previousSecond = fingers.size() > 1 ? fingers[1].pos : Graphics::Point {};
    auto previous = finger->pos;
    finger->pos = event.pos;

    if (fingers.size() == 1)
        dragWithOneFinger(event, previous);
    else
        pinchWithTwoFingers(previousFirst, previousSecond);
}

void TouchNavigation::touchEnded(const Graphics::TouchEvent& event)
{
    auto wasDragging = fingers.size() == 1;
    fingers.removeIndexesMatching([&event](const Finger& finger)
                                  { return finger.id == event.id; });

    if (wasDragging && fingers.empty())
        target.mouseUp(mouseFromTouch(
            Graphics::MouseEventType::Up, Graphics::MouseButton::Left, event));
}

void TouchNavigation::dragWithOneFinger(const Graphics::TouchEvent& event,
                                        Graphics::Point previous)
{
    auto drag = mouseFromTouch(
        Graphics::MouseEventType::Dragged, Graphics::MouseButton::Left, event);
    drag.delta = event.pos - previous;
    drag.rawDelta = drag.delta;
    target.mouseDragged(drag);
}

void TouchNavigation::pinchWithTwoFingers(Graphics::Point previousFirst,
                                          Graphics::Point previousSecond)
{
    auto first = fingers[0].pos;
    auto second = fingers[1].pos;
    auto previousSpan = previousFirst.distanceTo(previousSecond);
    auto span = first.distanceTo(second);
    auto centre = midpoint(first, second);

    auto pan = Graphics::MouseEvent {};
    pan.type = Graphics::MouseEventType::Dragged;
    pan.button = Graphics::MouseButton::Right;
    pan.pos = centre;
    pan.delta = centre - midpoint(previousFirst, previousSecond);
    pan.rawDelta = pan.delta;
    pan.fromTouch = true;
    target.mouseDragged(pan);

    if (previousSpan > 0.f && span > 0.f)
    {
        auto magnify = Graphics::MouseEvent {};
        magnify.type = Graphics::MouseEventType::Magnify;
        magnify.pos = centre;
        magnify.magnifyScale = span / previousSpan;
        magnify.scrollPhase = Graphics::ScrollPhase::Changed;
        magnify.fromTouch = true;
        target.mouseMagnify(magnify);
    }
}
} // namespace BlenderSupport::Render
