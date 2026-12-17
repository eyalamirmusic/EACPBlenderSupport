#include <BlenderSupportRender/BlenderSupportRender.h>

#include <NanoTest/NanoTest.h>
#include <eacp/Core/Maths/Maths.h>

using namespace nano;
using namespace BlenderSupport::Render;
using eacp::Maths::nearlyEqual;
using Graphics::MouseButton;
using Graphics::MouseEvent;
using Graphics::MouseEventType;
using Graphics::Point;
using Graphics::TouchEvent;

namespace
{
struct RecordedGestures
{
    eacp::Vector<MouseEvent> downs;
    eacp::Vector<MouseEvent> drags;
    eacp::Vector<MouseEvent> ups;
    eacp::Vector<MouseEvent> magnifies;

    MouseGestureTarget target()
    {
        auto result = MouseGestureTarget {};
        result.mouseDown = [this](const MouseEvent& e) { downs.add(e); };
        result.mouseDragged = [this](const MouseEvent& e) { drags.add(e); };
        result.mouseUp = [this](const MouseEvent& e) { ups.add(e); };
        result.mouseMagnify = [this](const MouseEvent& e) { magnifies.add(e); };
        return result;
    }
};

TouchEvent touch(int id, Point pos, int tapCount = 1)
{
    auto event = TouchEvent {};
    event.id = id;
    event.pos = pos;
    event.downPos = pos;
    event.tapCount = tapCount;
    return event;
}

bool nearPoint(Point a, Point b)
{
    return nearlyEqual(a.x, b.x, 1e-4f) && nearlyEqual(a.y, b.y, 1e-4f);
}
} // namespace

auto tOneFingerDrags = test("TouchNavigation/oneFingerIsALeftDrag") = []
{
    auto gestures = RecordedGestures {};
    auto navigation = TouchNavigation {gestures.target()};

    navigation.touchBegan(touch(1, {10.f, 20.f}));
    navigation.touchMoved(touch(1, {15.f, 18.f}));
    navigation.touchEnded(touch(1, {15.f, 18.f}));

    check(gestures.downs.size() == 1);
    check(gestures.downs[0].button == MouseButton::Left);
    check(gestures.downs[0].type == MouseEventType::Down);
    check(gestures.downs[0].fromTouch);

    check(gestures.drags.size() == 1);
    check(gestures.drags[0].button == MouseButton::Left);
    check(nearPoint(gestures.drags[0].delta, {5.f, -2.f}));

    check(gestures.ups.size() == 1);
    check(gestures.magnifies.empty());
    check(navigation.fingerCount() == 0);
};

auto tDoubleTap = test("TouchNavigation/doubleTapIsADoubleClick") = []
{
    auto gestures = RecordedGestures {};
    auto navigation = TouchNavigation {gestures.target()};

    navigation.touchBegan(touch(1, {10.f, 10.f}, 2));

    check(gestures.downs.size() == 1);
    check(gestures.downs[0].clickCount == 2);
    check(isReframeClick(gestures.downs[0]));
};

auto tPinch = test("TouchNavigation/twoFingersPinchAndPan") = []
{
    auto gestures = RecordedGestures {};
    auto navigation = TouchNavigation {gestures.target()};

    navigation.touchBegan(touch(1, {0.f, 0.f}));
    navigation.touchBegan(touch(2, {10.f, 0.f}));
    check(navigation.fingerCount() == 2);
    check(gestures.downs.size() == 1);

    navigation.touchMoved(touch(2, {20.f, 0.f}));

    check(gestures.drags.size() == 1);
    check(gestures.drags[0].button == MouseButton::Right);
    check(isPanDrag(gestures.drags[0]));
    check(nearPoint(gestures.drags[0].pos, {10.f, 0.f}));
    check(nearPoint(gestures.drags[0].delta, {5.f, 0.f}));

    check(gestures.magnifies.size() == 1);
    check(gestures.magnifies[0].type == MouseEventType::Magnify);
    check(nearlyEqual(gestures.magnifies[0].magnifyScale, 2.f, 1e-5f));
};

auto tPinchPairs = test("TouchNavigation/oneMouseUpEndsAPinch") = []
{
    auto gestures = RecordedGestures {};
    auto navigation = TouchNavigation {gestures.target()};

    navigation.touchBegan(touch(1, {0.f, 0.f}));
    navigation.touchBegan(touch(2, {10.f, 0.f}));
    navigation.touchEnded(touch(2, {10.f, 0.f}));
    check(gestures.ups.empty());
    check(navigation.fingerCount() == 1);

    navigation.touchEnded(touch(1, {0.f, 0.f}));
    check(gestures.downs.size() == 1);
    check(gestures.ups.size() == 1);
    check(navigation.fingerCount() == 0);
};

auto tUnknownFinger = test("TouchNavigation/unknownFingerIsIgnored") = []
{
    auto gestures = RecordedGestures {};
    auto navigation = TouchNavigation {gestures.target()};

    navigation.touchMoved(touch(7, {3.f, 3.f}));

    check(gestures.drags.empty());
    check(navigation.fingerCount() == 0);
};

auto tDefaultTarget = test("TouchNavigation/defaultTargetDoesNothing") = []
{
    auto navigation = TouchNavigation {MouseGestureTarget {}};

    navigation.touchBegan(touch(1, {0.f, 0.f}));
    navigation.touchMoved(touch(1, {1.f, 1.f}));
    navigation.touchEnded(touch(1, {1.f, 1.f}));

    check(navigation.fingerCount() == 0);
};
