#include "GltfInternal.h"

#include <meshoptimizer.h>

#include <algorithm>
#include <cctype>
#include <string_view>

namespace BlenderSupport::Detail
{
namespace
{
bool isMeshoptExtension(std::string_view name)
{
    return name == "EXT_meshopt_compression" || name == "KHR_meshopt_compression";
}

std::string withoutSpaces(std::string_view text)
{
    auto result = std::string {};
    for (auto c: text)
        if (!std::isspace(static_cast<unsigned char>(c)))
            result += c;
    return result;
}

bool fitsIn(cgltf_size offset, cgltf_size size, cgltf_size total)
{
    return offset <= total && size <= total - offset;
}

std::string checkLayout(const cgltf_buffer_view& view)
{
    const auto& compression = view.meshopt_compression;
    const auto* source = compression.buffer;
    if (!source || !source->data || isMeshoptFallback(*source)
        || !fitsIn(compression.offset, compression.size, source->size))
        return "Meshopt source data is missing or out of range";
    if (!fitsIn(view.offset, view.size, view.buffer->size))
        return "Meshopt buffer view is out of range";
    if (!compression.count || !compression.stride
        || compression.count > view.size / compression.stride
        || view.size != compression.count * compression.stride
        || (view.stride && view.stride != compression.stride))
        return "Meshopt buffer view size does not match its count and stride";
    return {};
}

bool hasValidStride(const cgltf_meshopt_compression& compression)
{
    auto stride = compression.stride;
    switch (compression.mode)
    {
        case cgltf_meshopt_compression_mode_attributes:
            break;
        case cgltf_meshopt_compression_mode_triangles:
            if (compression.count % 3 != 0)
                return false;
            [[fallthrough]];
        case cgltf_meshopt_compression_mode_indices:
            return (stride == 2 || stride == 4)
                   && compression.filter == cgltf_meshopt_compression_filter_none;
        default:
            return false;
    }
    if (stride % 4 != 0 || stride > 256)
        return false;
    switch (compression.filter)
    {
        case cgltf_meshopt_compression_filter_octahedral:
        case cgltf_meshopt_compression_filter_color:
            return stride == 4 || stride == 8;
        case cgltf_meshopt_compression_filter_quaternion:
            return stride == 8;
        default:
            return true;
    }
}

void applyFilter(const cgltf_meshopt_compression& compression, void* destination)
{
    auto count = compression.count;
    auto stride = compression.stride;
    switch (compression.filter)
    {
        case cgltf_meshopt_compression_filter_octahedral:
            meshopt_decodeFilterOct(destination, count, stride);
            break;
        case cgltf_meshopt_compression_filter_quaternion:
            meshopt_decodeFilterQuat(destination, count, stride);
            break;
        case cgltf_meshopt_compression_filter_exponential:
            meshopt_decodeFilterExp(destination, count, stride);
            break;
        case cgltf_meshopt_compression_filter_color:
            meshopt_decodeFilterColor(destination, count, stride);
            break;
        default:
            break;
    }
}

int decode(const cgltf_meshopt_compression& compression, void* destination)
{
    auto* source = static_cast<const unsigned char*>(compression.buffer->data)
                   + compression.offset;
    auto count = compression.count;
    auto stride = compression.stride;
    auto size = compression.size;
    switch (compression.mode)
    {
        case cgltf_meshopt_compression_mode_attributes:
            return meshopt_decodeVertexBuffer(
                destination, count, stride, source, size);
        case cgltf_meshopt_compression_mode_triangles:
            return meshopt_decodeIndexBuffer(
                destination, count, stride, source, size);
        case cgltf_meshopt_compression_mode_indices:
            return meshopt_decodeIndexSequence(
                destination, count, stride, source, size);
        default:
            return -1;
    }
}

std::string decodeView(const cgltf_buffer_view& view)
{
    if (auto error = checkLayout(view); !error.empty())
        return error;
    const auto& compression = view.meshopt_compression;
    if (!hasValidStride(compression))
        return "Invalid meshopt compression mode, stride or filter";
    auto* destination = static_cast<std::uint8_t*>(view.buffer->data) + view.offset;
    if (decode(compression, destination) != 0)
        return "Corrupt meshopt compressed data";
    applyFilter(compression, destination);
    return {};
}
} // namespace

bool isMeshoptFallback(const cgltf_buffer& buffer)
{
    for (const auto& extension: Span(buffer.extensions, buffer.extensions_count))
        if (extension.name && extension.data && isMeshoptExtension(extension.name)
            && withoutSpaces(extension.data).find("\"fallback\":true")
                   != std::string::npos)
            return true;
    return false;
}

std::string decodeMeshopt(const cgltf_data& data)
{
    auto views = Span(data.buffer_views, data.buffer_views_count);
    auto readsFallback = [](const cgltf_buffer_view& view)
    { return view.buffer && isMeshoptFallback(*view.buffer); };

    for (const auto& view: views)
        if (!view.has_meshopt_compression && readsFallback(view))
            return "Uncompressed buffer view reads a meshopt fallback buffer";

    // A view into an ordinary buffer already has its uncompressed bytes.
    for (const auto& view: views)
        if (view.has_meshopt_compression && readsFallback(view))
            if (auto error = decodeView(view); !error.empty())
                return error;
    return {};
}
} // namespace BlenderSupport::Detail
