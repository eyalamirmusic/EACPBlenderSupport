#include "MaterialGrid.h"

#include <eacp/Core/Utils/Format.h>

#include <algorithm>

namespace BlenderSupport
{
namespace
{
float centredOffset(int index, int steps, float spacing)
{
    return (static_cast<float>(index) - static_cast<float>(steps - 1) * 0.5f)
           * spacing;
}

Material gridMaterial(const Vec4& baseColour, float metallic, float roughness)
{
    auto material = Material {};
    material.name = eacp::Strings::format(
        "Metallic {:.2f} Roughness {:.2f}", metallic, roughness);
    material.baseColourFactor = baseColour;
    material.metallicFactor = metallic;
    material.roughnessFactor = roughness;
    return material;
}
} // namespace

float gridFactor(int index, int steps)
{
    if (steps <= 1)
        return 0.f;

    return static_cast<float>(index) / static_cast<float>(steps - 1);
}

Model makeMaterialGrid(const MaterialGridSettings& settings)
{
    auto roughnessSteps = std::max(settings.roughnessSteps, 1);
    auto metallicSteps = std::max(settings.metallicSteps, 1);

    auto model = Model {};
    auto scene = Scene {};
    scene.name = "MaterialGrid";

    for (int metallicIndex = 0; metallicIndex < metallicSteps; ++metallicIndex)
    {
        for (int roughnessIndex = 0; roughnessIndex < roughnessSteps;
             ++roughnessIndex)
        {
            auto metallic = gridFactor(metallicIndex, metallicSteps);
            auto roughness = gridFactor(roughnessIndex, roughnessSteps);
            auto material = gridMaterial(settings.baseColour, metallic, roughness);

            auto sphereSettings = settings.sphere;
            sphereSettings.materialIndex = model.materials.size();

            auto mesh = Mesh {};
            mesh.name = material.name;
            mesh.primitives.add(makeUvSphere(sphereSettings));
            mesh.bounds = mesh.primitives[0].bounds;

            auto node = Node {};
            node.name = material.name;
            node.meshIndex = model.meshes.size();
            node.local.translation = {
                centredOffset(roughnessIndex, roughnessSteps, settings.spacing),
                centredOffset(metallicIndex, metallicSteps, settings.spacing),
                0.f};

            model.bounds.include(
                mesh.bounds.transformed(Mat4::translation(node.local.translation)));

            scene.roots.add(model.nodes.size());
            model.materials.add(std::move(material));
            model.meshes.add(std::move(mesh));
            model.nodes.add(std::move(node));
        }
    }

    model.scenes.add(std::move(scene));
    model.defaultScene = 0;
    return model;
}
} // namespace BlenderSupport
