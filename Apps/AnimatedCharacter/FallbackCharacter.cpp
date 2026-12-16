#include "FallbackCharacter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

namespace AnimatedCharacterDemo
{
using namespace BlenderSupport;

namespace
{
constexpr auto stripHeight = 1.5f;
constexpr auto stripHalfWidth = 0.12f;
constexpr auto rowCount = 13;
constexpr auto jointCount = 3;
constexpr Array<float, jointCount> jointHeights {0.f, 0.5f, 1.f};

Vertex stripVertex(float x, float y)
{
    auto vertex = Vertex {};
    vertex.position = {x, y, 0.f};
    vertex.normal = {0.f, 0.f, 1.f};
    vertex.tangent = {1.f, 0.f, 0.f, 1.f};
    vertex.uv0 = {x > 0.f ? 1.f : 0.f, y / stripHeight};

    auto upper = y < jointHeights[1] ? 1 : 2;
    auto lower = upper - 1;
    auto span = jointHeights[upper] - jointHeights[lower];
    auto blend = std::clamp((y - jointHeights[lower]) / span, 0.f, 1.f);

    vertex.joints = Array<std::uint16_t, 4> {
        static_cast<std::uint16_t>(lower), static_cast<std::uint16_t>(upper), 0, 0};
    vertex.weights = {1.f - blend, blend, 0.f, 0.f};
    return vertex;
}

Primitive makeStrip()
{
    auto strip = Primitive {};
    strip.materialIndex = 0;

    for (int row = 0; row < rowCount; ++row)
    {
        auto y =
            stripHeight * static_cast<float>(row) / static_cast<float>(rowCount - 1);
        strip.vertices.add(stripVertex(-stripHalfWidth, y));
        strip.vertices.add(stripVertex(stripHalfWidth, y));
    }

    for (int row = 0; row + 1 < rowCount; ++row)
    {
        auto base = static_cast<std::uint32_t>(row * 2);
        strip.indices.add({base, base + 1, base + 3, base, base + 3, base + 2});
    }

    for (const auto& vertex: strip.vertices)
        strip.bounds.include(vertex.position);

    return strip;
}

Material stripMaterial()
{
    auto material = Material {};
    material.name = "Strip";
    material.baseColourFactor = {0.85f, 0.42f, 0.22f, 1.f};
    material.metallicFactor = 0.f;
    material.roughnessFactor = 0.5f;
    material.doubleSided = true;
    return material;
}

Quat rotationZ(float radians)
{
    return Quat {0.f, 0.f, std::sin(radians * 0.5f), std::cos(radians * 0.5f)};
}

AnimationSampler rotationKeys(const Vector<float>& times,
                              const Vector<float>& angles)
{
    auto sampler = AnimationSampler {};
    sampler.interpolation = Interpolation::Linear;
    sampler.times = times;
    sampler.components = 4;

    for (auto angle: angles)
    {
        auto rotation = rotationZ(angle);
        sampler.values.add({rotation.x, rotation.y, rotation.z, rotation.w});
    }

    return sampler;
}

Animation makeClip(const std::string& name,
                   const Vector<float>& times,
                   const Vector<float>& middleAngles,
                   const Vector<float>& topAngles)
{
    auto clip = Animation {};
    clip.name = name;
    clip.samplers.add(rotationKeys(times, middleAngles));
    clip.samplers.add(rotationKeys(times, topAngles));
    clip.channels.add(AnimationChannel {0, 2, AnimationPath::Rotation});
    clip.channels.add(AnimationChannel {1, 3, AnimationPath::Rotation});
    return clip;
}

void addJointChain(Model& model)
{
    auto skin = Skin {};
    skin.name = "Chain";

    for (int i = 0; i < jointCount; ++i)
    {
        auto node = Node {};
        node.name = "Joint" + std::to_string(i);
        auto previous = i > 0 ? jointHeights[i - 1] : 0.f;
        node.local.translation = {0.f, jointHeights[i] - previous, 0.f};

        auto nodeIndex = model.nodes.size();

        if (i > 0)
        {
            node.parent = nodeIndex - 1;
            model.nodes[nodeIndex - 1].children.add(nodeIndex);
        }
        else
        {
            model.scenes[0].roots.add(nodeIndex);
        }

        model.nodes.add(std::move(node));
        skin.joints.add(nodeIndex);
        skin.inverseBindMatrices.add(
            Mat4::translation({0.f, -jointHeights[i], 0.f}));
    }

    skin.skeletonRoot = skin.joints[0];
    model.skins.add(std::move(skin));
}
} // namespace

Model makeFallbackCharacter()
{
    auto model = Model {};
    model.materials.add(stripMaterial());

    auto mesh = Mesh {};
    mesh.name = "Strip";
    mesh.primitives.add(makeStrip());
    mesh.bounds = mesh.primitives[0].bounds;
    model.bounds = mesh.bounds;
    model.meshes.add(std::move(mesh));

    model.scenes.add(Scene {"Default", {}});
    model.defaultScene = 0;

    auto meshNode = Node {};
    meshNode.name = "Strip";
    meshNode.meshIndex = 0;
    meshNode.skinIndex = 0;
    model.nodes.add(std::move(meshNode));
    model.scenes[0].roots.add(0);

    addJointChain(model);

    model.animations.add(
        makeClip("Bend", {0.f, 1.f, 2.f}, {0.f, 0.6f, 0.f}, {0.f, 0.6f, 0.f}));
    model.animations.add(makeClip("Wave",
                                  {0.f, 0.75f, 1.5f, 2.25f, 3.f},
                                  {0.f, -0.5f, 0.f, 0.5f, 0.f},
                                  {0.f, 0.9f, 0.f, -0.9f, 0.f}));
    return model;
}
} // namespace AnimatedCharacterDemo
