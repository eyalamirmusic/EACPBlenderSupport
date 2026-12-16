#include "GltfInternal.h"
#include "ImageDecode.h"

#include <eacp/Core/Platform/Platform.h>
#include <eacp/Core/Threads/ThreadPool.h>
#include <eacp/Core/Utils/Base64.h>
#include <eacp/Core/Utils/Files.h>
#include <eacp/Core/Utils/StdPath.h>

#include <cgltf.h>

#include <limits>

namespace BlenderSupport::Detail
{
eacp::Vector<std::uint8_t> loadUri(const char* uri,
                                   const std::filesystem::path& directory)
{
    if (!uri || !*uri)
        return {};

    std::string source(uri);
    std::string bytes;
    if (source.starts_with("data:"))
    {
        auto comma = source.find(',');
        if (comma == std::string::npos)
            return {};

        auto data = source.substr(comma + 1);
        data.resize(cgltf_decode_uri(data.data()));
        if (std::string_view(source).substr(0, comma).ends_with(";base64"))
        {
            auto decoded = eacp::Base64::decode(data);
            if (!decoded)
                return {};
            bytes = std::move(*decoded);
        }
        else
            bytes = std::move(data);
    }
    else
    {
        namespace fs = std::filesystem;
        source.resize(cgltf_decode_uri(source.data()));
        if (source.find('\0') != std::string::npos
            || source.find_first_of(":\\") != std::string::npos)
            return {};

        auto path = eacp::toStdPath(source);
        if (path.has_root_path())
            return {};

        // Keep external resources inside the model directory, including symlinks.
        std::error_code error;
        auto root =
            fs::canonical(directory.empty() ? fs::path(".") : directory, error);
        if (error)
            return {};
        auto file = fs::canonical(root / path, error);
        if (error || !fs::is_regular_file(file, error))
            return {};
        auto relative = file.lexically_relative(root);
        if (relative.empty() || *relative.begin() == "..")
            return {};
        bytes = eacp::Files::readFile(file);
    }

    if (bytes.size() > std::numeric_limits<int>::max())
        return {};
    eacp::Vector<std::uint8_t> result;
    result.assign(bytes.begin(), bytes.end());
    return result;
}

namespace
{
Wrap wrap(cgltf_wrap_mode mode)
{
    if (mode == cgltf_wrap_mode_clamp_to_edge)
        return Wrap::ClampToEdge;
    if (mode == cgltf_wrap_mode_mirrored_repeat)
        return Wrap::MirroredRepeat;
    return Wrap::Repeat;
}

Sampler sampler(const cgltf_sampler& source)
{
    Sampler result;
    result.wrapS = wrap(source.wrap_s);
    result.wrapT = wrap(source.wrap_t);
    if (source.mag_filter == cgltf_filter_type_nearest)
        result.magFilter = Filter::Nearest;

    const auto filter = source.min_filter;
    if (filter == cgltf_filter_type_nearest
        || filter == cgltf_filter_type_nearest_mipmap_nearest
        || filter == cgltf_filter_type_nearest_mipmap_linear)
        result.minFilter = Filter::Nearest;

    if (filter == cgltf_filter_type_nearest || filter == cgltf_filter_type_linear)
        result.mipFilter = MipFilter::Disabled;
    if (filter == cgltf_filter_type_nearest_mipmap_nearest
        || filter == cgltf_filter_type_linear_mipmap_nearest)
        result.mipFilter = MipFilter::Nearest;
    return result;
}

TextureSlot
    slot(const cgltf_data& data, const cgltf_texture_view& view, bool srgb = false)
{
    TextureSlot result;
    result.srgb = srgb;
    if (view.texture)
        result.textureIndex =
            static_cast<int>(cgltf_texture_index(&data, view.texture));
    result.texCoord = view.texcoord;
    if (view.has_transform)
    {
        auto& transform = view.transform;
        result.transform.offset = {transform.offset[0], transform.offset[1]};
        result.transform.rotation = transform.rotation;
        result.transform.scale = {transform.scale[0], transform.scale[1]};
        if (transform.has_texcoord)
            result.texCoord = transform.texcoord;
    }
    return result;
}

Material material(const cgltf_data& data, const cgltf_material& source)
{
    Material result;
    if (source.name)
        result.name = source.name;

    const auto& pbr = source.pbr_metallic_roughness;
    const auto& colour = pbr.base_color_factor;
    result.baseColourFactor = {colour[0], colour[1], colour[2], colour[3]};
    result.baseColourTexture = slot(data, pbr.base_color_texture, true);
    result.metallicFactor = pbr.metallic_factor;
    result.roughnessFactor = pbr.roughness_factor;
    result.metallicRoughnessTexture = slot(data, pbr.metallic_roughness_texture);
    result.normalTexture = slot(data, source.normal_texture);
    if (source.normal_texture.texture)
        result.normalScale = source.normal_texture.scale;
    result.occlusionTexture = slot(data, source.occlusion_texture);
    if (source.occlusion_texture.texture)
        result.occlusionStrength = source.occlusion_texture.scale;
    result.emissiveTexture = slot(data, source.emissive_texture, true);
    const auto& emissive = source.emissive_factor;
    result.emissiveFactor = {emissive[0], emissive[1], emissive[2]};
    if (source.has_emissive_strength)
        result.emissiveStrength = source.emissive_strength.emissive_strength;

    if (source.alpha_mode == cgltf_alpha_mode_mask)
        result.alphaMode = AlphaMode::Mask;
    if (source.alpha_mode == cgltf_alpha_mode_blend)
        result.alphaMode = AlphaMode::Blend;
    result.alphaCutoff = source.alpha_cutoff;
    result.doubleSided = source.double_sided != 0;
    result.unlit = source.unlit != 0;
    return result;
}

std::optional<ImageData> decode(const cgltf_image& image,
                                const std::filesystem::path& directory)
{
    if (auto* view = image.buffer_view)
    {
        if (image.uri || !view->buffer || view->offset > view->buffer->size
            || view->size > view->buffer->size - view->offset)
            return {};
        auto* bytes = cgltf_buffer_view_data(view);
        if (!bytes)
            return {};
        return decodeRgba8({bytes, view->size});
    }
    auto bytes = loadUri(image.uri, directory);
    return decodeRgba8({bytes.data(), bytes.getSize()});
}
} // namespace

std::string importMaterials(const cgltf_data& data,
                            Model& model,
                            const std::filesystem::path& directory)
{
    for (cgltf_size i = 0; i < data.samplers_count; ++i)
        model.samplers.add(sampler(data.samplers[i]));
    for (cgltf_size i = 0; i < data.textures_count; ++i)
    {
        auto& source = data.textures[i];
        if (!source.image)
            return "Texture " + std::to_string(i) + " has no supported image";
        TextureRef texture;
        texture.imageIndex =
            static_cast<int>(cgltf_image_index(&data, source.image));
        if (source.sampler)
            texture.samplerIndex =
                static_cast<int>(cgltf_sampler_index(&data, source.sampler));
        model.textures.add(texture);
    }
    for (cgltf_size i = 0; i < data.materials_count; ++i)
        model.materials.add(material(data, data.materials[i]));

    // Fix the storage before submitting tasks. Each worker owns a distinct image.
    model.images.resize(static_cast<int>(data.images_count));
    std::optional<eacp::Threads::TaskGroup> jobs;
    if (data.images_count > 1 && eacp::Platform::hasThreads())
        jobs.emplace();

    for (int i = 0; i < model.images.size(); ++i)
    {
        auto work = [&, i]
        {
            auto& source = data.images[i];
            if (auto image = decode(source, directory))
            {
                if (source.name)
                    image->name = source.name;
                model.images[i] = std::move(*image);
            }
        };
        if (!jobs || !jobs->submit(work))
            work();
    }

    if (jobs)
        jobs->wait();
    for (int i = 0; i < model.images.size(); ++i)
        if (model.images[i].width == 0)
            return "Could not read or decode image " + std::to_string(i);

    return {};
}
} // namespace BlenderSupport::Detail
