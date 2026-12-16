#include "Skeleton.h"

#include <cstdint>

namespace BlenderSupport
{
namespace
{
Vec3 positionOf(Span<const Mat4> worldMatrices, int nodeIndex)
{
    return transformPoint(worldMatrices[nodeIndex], Vec3 {});
}

bool isValidNode(Span<const Mat4> worldMatrices, int nodeIndex)
{
    return nodeIndex >= 0 && nodeIndex < worldMatrices.size();
}

Vector<std::uint8_t> jointMask(const Model& model, const Skin& skin)
{
    auto mask = Vector<std::uint8_t> {};
    mask.resize(model.nodes.size(), 0);

    for (auto joint: skin.joints)
        if (joint >= 0 && joint < mask.size())
            mask[joint] = 1;

    return mask;
}
} // namespace

Vector<Vec3> jointPositions(const Model& model, Span<const Mat4> worldMatrices)
{
    auto seen = Vector<std::uint8_t> {};
    seen.resize(model.nodes.size(), 0);

    auto positions = Vector<Vec3> {};

    for (const auto& skin: model.skins)
    {
        for (auto joint: skin.joints)
        {
            if (!isValidNode(worldMatrices, joint) || joint >= seen.size()
                || seen[joint] != 0)
                continue;

            seen[joint] = 1;
            positions.add(positionOf(worldMatrices, joint));
        }
    }

    return positions;
}

Vector<BoneSegment> boneSegments(const Model& model, Span<const Mat4> worldMatrices)
{
    auto segments = Vector<BoneSegment> {};

    for (const auto& skin: model.skins)
    {
        auto isJoint = jointMask(model, skin);

        for (auto joint: skin.joints)
        {
            if (!isValidNode(worldMatrices, joint) || joint >= model.nodes.size())
                continue;

            auto parent = model.nodes[joint].parent;

            if (!isValidNode(worldMatrices, parent) || parent >= isJoint.size()
                || isJoint[parent] == 0)
                continue;

            segments.add(BoneSegment {positionOf(worldMatrices, parent),
                                      positionOf(worldMatrices, joint)});
        }
    }

    return segments;
}
} // namespace BlenderSupport
