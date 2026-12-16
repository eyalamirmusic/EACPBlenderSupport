#include "GltfInternal.h"

#include <algorithm>

namespace BlenderSupport::Detail
{
namespace
{
using namespace eacp::Maths;

template <typename T>
int indexOf(const T* item, const T* array)
{
    return item ? static_cast<int>(item - array) : -1;
}

Vec3 vector3(const float* v)
{
    return {v[0], v[1], v[2]};
}

TRS localTransform(const cgltf_node& node)
{
    if (node.has_matrix)
    {
        Mat4 matrix;
        std::copy_n(node.matrix, 16, matrix.values.begin());
        return matrix.decompose();
    }
    auto q = node.rotation;
    return {
        vector3(node.translation), {q[0], q[1], q[2], q[3]}, vector3(node.scale)};
}

void calculateBounds(Model& model)
{
    struct Visit
    {
        int index;
        Mat4 parent;
    };
    eacp::Vector<Visit> stack;
    if (model.defaultScene >= 0)
    {
        for (auto root: model.scenes[model.defaultScene].roots)
            stack.add(Visit {root, {}});
    }
    else
    {
        for (int i = 0; i < model.nodes.size(); ++i)
            if (model.nodes[i].parent < 0)
                stack.add(Visit {i, {}});
        if (model.nodes.empty())
            for (const auto& mesh: model.meshes)
                model.bounds.include(mesh.bounds);
    }
    while (!stack.empty())
    {
        auto [index, parent] = stack.back();
        stack.pop_back();
        const auto& node = model.nodes[index];
        const auto& t = node.local;
        auto world = parent * Mat4::fromTRS(t.translation, t.rotation, t.scale);
        if (node.meshIndex >= 0)
            model.bounds.include(
                model.meshes[node.meshIndex].bounds.transformed(world));
        for (auto child: node.children)
            stack.add(Visit {child, world});
    }
}
} // namespace

std::string importScene(const cgltf_data& data, Model& model)
{
    for (const auto& source: std::span(data.cameras, data.cameras_count))
    {
        auto& camera = model.cameras.emplace_back();
        if (source.name)
            camera.name = source.name;
        if (source.type == cgltf_camera_type_perspective)
        {
            const auto& p = source.data.perspective;
            Perspective projection;
            projection.verticalFov = p.yfov;
            projection.nearPlane = p.znear;
            if (p.has_zfar)
                projection.farPlane = p.zfar;
            if (p.has_aspect_ratio)
                projection.aspectRatio = p.aspect_ratio;
            camera.projection = projection;
        }
        else if (source.type == cgltf_camera_type_orthographic)
        {
            const auto& o = source.data.orthographic;
            camera.projection = Orthographic {o.xmag, o.ymag, o.znear, o.zfar};
        }
        else
            return "Invalid camera projection";
    }
    for (const auto& source: std::span(data.lights, data.lights_count))
    {
        auto& light = model.lights.emplace_back();
        if (source.name)
            light.name = source.name;
        light.colour = vector3(source.color);
        light.intensity = source.intensity;
        if (source.range > 0)
            light.range = source.range;
        if (source.type == cgltf_light_type_directional)
            light.type = LightType::Directional;
        else if (source.type == cgltf_light_type_spot)
        {
            light.type = LightType::Spot;
            light.innerConeAngle = source.spot_inner_cone_angle;
            light.outerConeAngle = source.spot_outer_cone_angle;
        }
        else if (source.type != cgltf_light_type_point)
            return "Invalid punctual light";
    }
    for (const auto& source: std::span(data.nodes, data.nodes_count))
    {
        auto& node = model.nodes.emplace_back();
        if (source.name)
            node.name = source.name;
        node.local = localTransform(source);
        node.parent = indexOf(source.parent, data.nodes);
        node.meshIndex = indexOf(source.mesh, data.meshes);
        node.cameraIndex = indexOf(source.camera, data.cameras);
        node.lightIndex = indexOf(source.light, data.lights);
        node.skinIndex = indexOf(source.skin, data.skins);
        for (auto child: std::span(source.children, source.children_count))
            node.children.add(indexOf(child, data.nodes));
        if (source.weights_count)
            node.weights.assign(source.weights,
                                source.weights + source.weights_count);
    }
    for (const auto& source: std::span(data.scenes, data.scenes_count))
    {
        auto& scene = model.scenes.emplace_back();
        if (source.name)
            scene.name = source.name;
        for (auto root: std::span(source.nodes, source.nodes_count))
            scene.roots.add(indexOf(root, data.nodes));
    }
    model.defaultScene = indexOf(data.scene, data.scenes);
    if (model.defaultScene < 0 && !model.scenes.empty())
        model.defaultScene = 0;
    calculateBounds(model);
    for (const auto& source: std::span(data.skins, data.skins_count))
    {
        auto& skin = model.skins.emplace_back();
        if (source.name)
            skin.name = source.name;
        skin.skeletonRoot = indexOf(source.skeleton, data.nodes);
        auto matrices = source.inverse_bind_matrices;
        if (matrices
            && (matrices->type != cgltf_type_mat4
                || matrices->component_type != cgltf_component_type_r_32f
                || matrices->count < source.joints_count || matrices->stride != 64))
            return "Invalid inverse bind matrices";
        for (size_t i = 0; i < source.joints_count; ++i)
        {
            skin.joints.add(indexOf(source.joints[i], data.nodes));
            auto& matrix = skin.inverseBindMatrices.emplace_back();
            if (matrices
                && !cgltf_accessor_read_float(matrices, i, matrix.values.data(), 16))
                return "Cannot read inverse bind matrix";
        }
    }
    if (data.animations_count)
        model.warnings.add("Animation clips are not imported yet");
    return {};
}
} // namespace BlenderSupport::Detail
