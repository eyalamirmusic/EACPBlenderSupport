#pragma once

#include "GltfInternal.h"

#include <cmath>

namespace BlenderSupport::Detail
{
// Sparse values are tightly packed even when the base view is interleaved.
// cgltf's per-element sparse path uses the base stride for both.
template <typename Store>
bool readElements(cgltf_accessor base, Store store)
{
    auto sparse = base.is_sparse;
    base.is_sparse = false;
    for (auto i = cgltf_size {}; i < base.count; ++i)
        if (!store(base, i, i))
            return false;

    if (!sparse)
        return true;

    auto& patch = base.sparse;
    auto indices = cgltf_accessor {};
    indices.buffer_view = patch.indices_buffer_view;
    indices.offset = patch.indices_byte_offset;
    indices.component_type = patch.indices_component_type;
    indices.type = cgltf_type_scalar;
    indices.stride = cgltf_component_size(indices.component_type);
    indices.count = patch.count;
    auto values = base;
    values.buffer_view = patch.values_buffer_view;
    values.offset = patch.values_byte_offset;
    values.count = patch.count;
    values.stride = cgltf_calc_size(values.type, values.component_type);

    auto previous = cgltf_size {};
    for (auto i = cgltf_size {}; i < patch.count; ++i)
    {
        auto index = cgltf_accessor_read_index(&indices, i);
        if (index >= base.count || (i && index <= previous)
            || !store(values, i, index))
            return false;
        previous = index;
    }
    return true;
}

// Reads every element as floats (normalised integers mapped to [0, 1] or
// [-1, 1], other integers as their value), padding a vec3's w with 1.
template <typename Store>
bool readAttribute(const cgltf_accessor* attribute, cgltf_type type, Store store)
{
    if (!attribute)
        return true;
    if (attribute->type != type)
        return false;
    return readElements(*attribute,
                        [&](const cgltf_accessor& data, auto i, auto index)
                        {
                            auto v = Array<float, 4> {};
                            if (!cgltf_accessor_read_float(&data, i, v.data(), 4))
                                return false;
                            for (auto value: v)
                                if (!std::isfinite(value))
                                    return false;
                            if (type == cgltf_type_vec3)
                                v[3] = 1;
                            store(index, Vec4 {v[0], v[1], v[2], v[3]});
                            return true;
                        });
}

inline bool isFloat(const cgltf_accessor& accessor)
{
    return accessor.component_type == cgltf_component_type_r_32f;
}

inline bool isSmallInteger(const cgltf_accessor& accessor)
{
    switch (accessor.component_type)
    {
        case cgltf_component_type_r_8:
        case cgltf_component_type_r_8u:
        case cgltf_component_type_r_16:
        case cgltf_component_type_r_16u:
            return true;
        default:
            return false;
    }
}

// Directions (normals, tangents, rotations) quantised by KHR_mesh_quantization
// and EXT_mesh_gpu_instancing: float, or signed normalised 8 or 16 bit.
inline bool isFloatOrSignedNormalized(const cgltf_accessor& accessor)
{
    return isFloat(accessor)
           || (accessor.normalized
               && (accessor.component_type == cgltf_component_type_r_8
                   || accessor.component_type == cgltf_component_type_r_16));
}

// Positions, offsets, scales and texture coordinates: float, or any 8 or 16
// bit integer, normalised or not.
inline bool isFloatOrSmallInteger(const cgltf_accessor& accessor)
{
    return isFloat(accessor) || isSmallInteger(accessor);
}
} // namespace BlenderSupport::Detail
