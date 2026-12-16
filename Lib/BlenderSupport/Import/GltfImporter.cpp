#include "GltfInternal.h"

#include <eacp/Core/Utils/MemoryMappedFile.h>

#include <memory>
#include <string_view>

namespace BlenderSupport
{
namespace
{
bool supported(std::string_view extension)
{
    return extension == "KHR_lights_punctual" || extension == "KHR_texture_transform"
           || extension == "KHR_materials_unlit"
           || extension == "KHR_materials_emissive_strength";
}

// cgltf_validate reads index buffers. Check ranges without overflowing before
// letting it inspect any binary data.
bool fits(const cgltf_buffer_view* view,
          size_t offset,
          size_t count,
          size_t stride,
          size_t width,
          size_t alignment)
{
    return view && alignment && count && stride >= width
           && (view->offset + offset) % alignment == 0 && stride % alignment == 0
           && offset <= view->size && width <= view->size - offset
           && count - 1 <= (view->size - offset - width) / stride;
}

bool validLayout(const cgltf_data& data)
{
    for (const auto& view: std::span(data.buffer_views, data.buffer_views_count))
    {
        if (!view.buffer || view.offset > view.buffer->size
            || view.size > view.buffer->size - view.offset)
            return false;
    }
    for (const auto& a: std::span(data.accessors, data.accessors_count))
    {
        auto width = cgltf_calc_size(a.type, a.component_type);
        auto alignment = cgltf_component_size(a.component_type);
        if (!width || !a.count || a.count > 0x7fffffff / width)
            return false;
        if (a.buffer_view
            && !fits(a.buffer_view, a.offset, a.count, a.stride, width, alignment))
            return false;
        if (a.is_sparse)
        {
            const auto& s = a.sparse;
            auto index = cgltf_component_size(s.indices_component_type);
            if (s.count > a.count
                || !fits(s.indices_buffer_view,
                         s.indices_byte_offset,
                         s.count,
                         index,
                         index,
                         index)
                || !fits(s.values_buffer_view,
                         s.values_byte_offset,
                         s.count,
                         width,
                         width,
                         alignment))
                return false;
        }
    }
    return true;
}

ImportResult failure(std::string error)
{
    return {std::nullopt, std::move(error)};
}
} // namespace

ImportResult importGltf(const std::filesystem::path& file)
{
    eacp::MemoryMappedFile input(file);
    if (!input.isValid())
        return failure("Cannot open glTF file");
    return importGltf({input.bytes().data(), input.size()}, file.parent_path());
}

ImportResult importGltf(std::span<const std::uint8_t> bytes,
                        const std::filesystem::path& directory)
{
    cgltf_options options {};
    cgltf_data* raw = nullptr;
    if (bytes.empty()
        || cgltf_parse(&options, bytes.data(), bytes.size(), &raw)
               != cgltf_result_success)
        return failure("Invalid or truncated glTF/GLB");
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> owner(raw, cgltf_free);
    auto& data = *owner;
    if (!data.asset.version || std::string_view(data.asset.version) != "2.0")
        return failure("Expected glTF 2.0");

    Model model;
    for (auto name:
         std::span(data.extensions_required, data.extensions_required_count))
        if (!supported(name))
            return failure(std::string("Unsupported required extension: ") + name);
    for (auto name: std::span(data.extensions_used, data.extensions_used_count))
        if (!supported(name))
            model.warnings.add(std::string("Ignored extension: ") + name);

    eacp::Vector<eacp::Vector<std::uint8_t>> buffers;
    for (auto& buffer: std::span(data.buffers, data.buffers_count))
    {
        if (!buffer.uri)
        {
            if (&buffer != data.buffers || !data.bin || data.bin_size < buffer.size)
                return failure("Missing or truncated GLB buffer");
            buffer.data = const_cast<void*>(data.bin);
            continue;
        }
        auto& content = buffers.emplace_back(Detail::loadUri(buffer.uri, directory));
        if (content.empty() || static_cast<size_t>(content.size()) < buffer.size)
            return failure("Missing or truncated glTF buffer");
        buffer.data = content.data();
    }
    if (!validLayout(data) || cgltf_validate(&data) != cgltf_result_success)
        return failure("Invalid glTF layout or references");
    if (auto error = Detail::importMaterials(data, model, directory); !error.empty())
        return failure(error);
    if (auto error = Detail::importMeshes(data, model); !error.empty())
        return failure(error);
    if (auto error = Detail::importScene(data, model); !error.empty())
        return failure(error);
    return {std::move(model), {}};
}
} // namespace BlenderSupport
