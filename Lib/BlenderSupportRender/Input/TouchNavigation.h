#pragma once

#include <eacp/Core/Utils/Containers.h>
#include <eacp/Graphics/View/View.h>
#include <eacp/Graphics/Window/Display.h>

#include <functional>
#include <utility>

namespace BlenderSupport::Render
{
namespace Graphics = eacp::Graphics;

// Where TouchNavigation sends the mouse gestures it makes. Each does nothing
// until set.
struct MouseGestureTarget
{
    using Handler = std::function<void(const Graphics::MouseEvent&)>;

    Handler mouseDown = [](const Graphics::MouseEvent&) {};
    Handler mouseDragged = [](const Graphics::MouseEvent&) {};
    Handler mouseUp = [](const Graphics::MouseEvent&) {};
    Handler mouseMagnify = [](const Graphics::MouseEvent&) {};
};

// The target that calls the view's own mouse handlers.
MouseGestureTarget mouseGestureTargetFor(Graphics::View& view);

// Fingers as the mouse gestures OrbitControls answers: one finger drags with
// the left button (orbit) and a double tap is a double click (reframe); two
// pinch, as a trackpad's magnify (dolly), and move together as a right-button
// drag (pan).
class TouchNavigation
{
public:
    explicit TouchNavigation(Graphics::View& viewToDrive);
    explicit TouchNavigation(MouseGestureTarget targetToDrive);

    void touchBegan(const Graphics::TouchEvent& event);
    void touchMoved(const Graphics::TouchEvent& event);
    void touchEnded(const Graphics::TouchEvent& event);

    int fingerCount() const;

private:
    struct Finger
    {
        int id = 0;
        Graphics::Point pos;
    };

    Finger* findFinger(int id);
    void dragWithOneFinger(const Graphics::TouchEvent& event,
                           Graphics::Point previous);
    void pinchWithTwoFingers(Graphics::Point previousFirst,
                             Graphics::Point previousSecond);

    MouseGestureTarget target;
    eacp::Vector<Finger> fingers;
};

// A view that takes touches as TouchNavigation's gestures wherever a finger is
// the primary pointer (iOS, Android, a phone's browser), and the mouse as
// before everywhere else.
template <typename ViewType>
class TouchNavigable : public ViewType
{
public:
    template <typename... Args>
    explicit TouchNavigable(Args&&... args)
        : ViewType(std::forward<Args>(args)...)
    {
        this->setHandlesTouchEvents(Graphics::primaryPointerIsTouch());
    }

    void touchBegan(const Graphics::TouchEvent& event) override
    {
        navigation.touchBegan(event);
    }

    void touchMoved(const Graphics::TouchEvent& event) override
    {
        navigation.touchMoved(event);
    }

    void touchEnded(const Graphics::TouchEvent& event) override
    {
        navigation.touchEnded(event);
    }

private:
    TouchNavigation navigation {static_cast<Graphics::View&>(*this)};
};
} // namespace BlenderSupport::Render
