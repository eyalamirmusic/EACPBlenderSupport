#include <BlenderSupport/Maths/Bounds.h>

#include <NanoTest/NanoTest.h>

using namespace nano;
using namespace BlenderSupport;

auto tEmptyBounds = test("Bounds/emptyAndSinglePoint") = []
{
    auto bounds = Bounds {};
    check(bounds.empty());
    check(bounds.size() == Vec3 {});
    check(bounds.centre() == Vec3 {});
    check(bounds.transformed(Mat4::translation({1, 2, 3})).empty());

    auto point = Vec3 {2, -4, 8};
    bounds.include(point);
    bounds.include(Bounds {});
    check(!bounds.empty());
    check(bounds.centre() == point);
    check(bounds.size() == Vec3 {});
};

auto tUnionBounds = test("Bounds/union") = []
{
    auto bounds = Bounds {};
    bounds.include(Vec3 {4, -3, 7});
    bounds.include(Vec3 {2, -1, 5});
    bounds.include(Bounds {{3, -7, 6}, {8, -5, 9}});
    check(bounds.minimum == Vec3 {2, -7, 5});
    check(bounds.maximum == Vec3 {8, -1, 9});
    check(bounds.centre() == Vec3 {5, -4, 7});
    check(bounds.size() == Vec3 {6, 6, 4});
};

auto tTransformBounds = test("Bounds/mirroredAndSheared") = []
{
    auto bounds = Bounds {{1, 2, 3}, {4, 5, 6}};
    auto matrix = Mat4::scale({-2, 3, 0});
    matrix.at(1, 0) = 1;
    auto world = bounds.transformed(Mat4::translation({1, 2, 3}) * matrix);
    check(world.minimum == Vec3 {-5, 8, 3});
    check(world.maximum == Vec3 {4, 17, 3});
};
