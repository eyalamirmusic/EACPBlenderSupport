#pragma once

namespace BlenderSupport
{
// index brought into [0, count) the way a carousel wraps: -1 is the last, count
// the first. count must be positive.
constexpr int wrapIndex(int index, int count)
{
    return (index % count + count) % count;
}
} // namespace BlenderSupport
