#include "SkinPalette.h"

namespace BlenderSupport
{
namespace
{
Mat4 worldOf(Span<const Mat4> worldMatrices, int nodeIndex)
{
    if (nodeIndex < 0 || nodeIndex >= worldMatrices.size())
        return {};

    return worldMatrices[nodeIndex];
}

Mat4 meshSpaceFromWorld(Span<const Mat4> worldMatrices, int meshNodeIndex)
{
    if (meshNodeIndex < 0)
        return {};

    return worldOf(worldMatrices, meshNodeIndex).inverted();
}
} // namespace

Vector<Mat4> jointMatrices(const Model& model,
                           int skinIndex,
                           Span<const Mat4> worldMatrices,
                           int meshNodeIndex)
{
    auto palette = Vector<Mat4> {};

    if (skinIndex < 0 || skinIndex >= model.skins.size())
        return palette;

    const auto& skin = model.skins[skinIndex];
    auto meshSpace = meshSpaceFromWorld(worldMatrices, meshNodeIndex);

    for (int i = 0; i < skin.joints.size(); ++i)
    {
        auto inverseBind = i < skin.inverseBindMatrices.size()
                               ? skin.inverseBindMatrices[i]
                               : Mat4 {};

        palette.add(meshSpace * worldOf(worldMatrices, skin.joints[i])
                    * inverseBind);
    }

    return palette;
}
} // namespace BlenderSupport
