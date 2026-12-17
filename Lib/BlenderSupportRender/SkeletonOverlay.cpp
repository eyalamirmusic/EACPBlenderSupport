#include "SkeletonOverlay.h"

#include "Shaders/OverlayShader.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

namespace BlenderSupport::Render
{
namespace
{
constexpr auto minimumClipW = 1e-4f;

struct ScreenSpace
{
    const Mat4& viewProjection;
    Vec2 halfSize;

    std::optional<Vec2> project(const Vec3& point) const
    {
        auto clip = viewProjection * Vec4 {point.x, point.y, point.z, 1.f};

        if (clip.w <= minimumClipW)
            return std::nullopt;

        return Vec2 {clip.x / clip.w, clip.y / clip.w};
    }

    Vec2 pixelsToClip(const Vec2& pixels) const
    {
        return {pixels.x / halfSize.x, pixels.y / halfSize.y};
    }
};

void addQuad(Vector<OverlayVertex>& vertices,
             const Array<Vec2, 4>& corners,
             const Vec4& colour)
{
    for (auto index: {0, 1, 2, 0, 2, 3})
        vertices.add(OverlayVertex {corners[index], colour});
}

void addBone(Vector<OverlayVertex>& vertices,
             const ScreenSpace& screen,
             const BoneSegment& bone,
             float width,
             const Vec4& colour)
{
    auto head = screen.project(bone.head);
    auto tail = screen.project(bone.tail);

    if (!head || !tail)
        return;

    auto along = Vec2 {(tail->x - head->x) * screen.halfSize.x,
                       (tail->y - head->y) * screen.halfSize.y};
    auto pixelLength = std::sqrt(along.x * along.x + along.y * along.y);

    if (pixelLength < 1e-3f)
        return;

    auto halfWidth = width * 0.5f;
    auto side = screen.pixelsToClip(
        {-along.y / pixelLength * halfWidth, along.x / pixelLength * halfWidth});

    addQuad(vertices,
            {{{head->x - side.x, head->y - side.y},
              {tail->x - side.x, tail->y - side.y},
              {tail->x + side.x, tail->y + side.y},
              {head->x + side.x, head->y + side.y}}},
            colour);
}

void addJoint(Vector<OverlayVertex>& vertices,
              const ScreenSpace& screen,
              const Vec3& joint,
              float size,
              const Vec4& colour)
{
    auto centre = screen.project(joint);

    if (!centre)
        return;

    auto half = screen.pixelsToClip({size * 0.5f, size * 0.5f});

    addQuad(vertices,
            {{{centre->x - half.x, centre->y - half.y},
              {centre->x + half.x, centre->y - half.y},
              {centre->x + half.x, centre->y + half.y},
              {centre->x - half.x, centre->y + half.y}}},
            colour);
}
} // namespace

SkeletonOverlay::SkeletonOverlay() = default;
SkeletonOverlay::~SkeletonOverlay() = default;
SkeletonOverlay::SkeletonOverlay(SkeletonOverlay&&) noexcept = default;
SkeletonOverlay& SkeletonOverlay::operator=(SkeletonOverlay&&) noexcept = default;

OverlayShader& SkeletonOverlay::shaderFor(const PipelineKey& key)
{
    for (auto& entry: pipelines)
        if (entry.key == key)
            return *entry.shader;

    auto shader = makeOwned<OverlayShader>();

    auto descriptor = GPU::RenderPipelineDescriptor {};
    descriptor.colorFormat = key.colorFormat;
    descriptor.sampleCount = key.sampleCount;
    descriptor.cullMode = GPU::CullMode::None;
    descriptor.blendMode = GPU::BlendMode::AlphaBlend;
    descriptor.depth = false;
    shader->prepare(descriptor);

    auto* pointer = shader.get();
    pipelines.add(PipelineEntry {key, std::move(shader)});
    return *pointer;
}

void SkeletonOverlay::draw(GPU::RenderPass& pass,
                           Span<const BoneSegment> bones,
                           Span<const Vec3> joints,
                           const Mat4& viewProjection,
                           const SkeletonOverlayOptions& options)
{
    auto width = static_cast<float>(pass.targetWidth());
    auto height = static_cast<float>(pass.targetHeight());

    if (width <= 0.f || height <= 0.f || (bones.empty() && joints.empty()))
        return;

    auto screen = ScreenSpace {viewProjection, {width * 0.5f, height * 0.5f}};
    auto vertices = Vector<OverlayVertex> {};

    for (const auto& bone: bones)
        addBone(vertices, screen, bone, options.boneWidth, options.boneColour);

    for (const auto& joint: joints)
        addJoint(vertices, screen, joint, options.jointSize, options.jointColour);

    if (vertices.empty())
        return;

    if (!vertexArena)
        vertexArena = makeOwned<GPU::StreamingBuffers>(GPU::BufferUsage::Vertex);

    auto bytes = static_cast<std::int64_t>(vertices.size()) * sizeof(OverlayVertex);
    auto range = vertexArena->write(vertices.data(), bytes);

    auto& shader = shaderFor({options.colorFormat, options.sampleCount});
    shader.opacity = options.opacity;
    pass.bind(shader, range);
    pass.draw(vertices.size());
}

void SkeletonOverlay::drawOver(GPU::Frame& frame,
                               const Model& model,
                               Span<const Mat4> nodeWorlds,
                               const SceneCamera& camera,
                               int targetSampleCount,
                               const SkeletonOverlayOptions& options)
{
    if (model.skins.empty())
        return;

    auto bones = boneSegments(model, nodeWorlds);
    auto joints = jointPositions(model, nodeWorlds);

    auto size = frame.pixelSize();
    auto aspect = size.y > 0.f ? size.x / size.y : 1.f;

    auto overlayOptions = options;
    overlayOptions.colorFormat = GPU::pixelFormatFor(frame.drawableFormat());
    overlayOptions.sampleCount = targetSampleCount;

    auto keepPicture = GPU::RenderPassDescriptor {};
    keepPicture.clear = false;
    auto pass = frame.beginPass(keepPicture);
    draw(pass, bones, joints, camera.viewProjection(aspect), overlayOptions);
}
} // namespace BlenderSupport::Render
