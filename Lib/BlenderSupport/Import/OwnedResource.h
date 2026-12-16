#pragma once

namespace BlenderSupport::Detail
{
// OwningPointer deletes the wrapper. The C library releases its own allocation.
template <typename T, auto release>
struct OwnedResource
{
    OwnedResource() = default;
    OwnedResource(const OwnedResource&) = delete;
    OwnedResource& operator=(const OwnedResource&) = delete;

    ~OwnedResource()
    {
        if (value)
            release(value);
    }

    T* value = nullptr;
};
} // namespace BlenderSupport::Detail
