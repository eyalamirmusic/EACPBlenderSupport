#include "BloomComposite.h"

namespace BlenderSupport::Blocks
{
using namespace eacp::GPU;

Float3 composeBloom(BloomCompositeUniforms& bloom,
                    const Float3& scene,
                    const Float4& fragmentCoordinate)
{
    auto uv = fragmentCoordinate.xy() * bloom.parameters.zw();
    auto blurred = sampleLevel(bloom.image, uv, 0.f).xyz() * bloom.parameters.y();
    return scene + blurred * bloom.parameters.x();
}

BloomCompositeProgram::BloomCompositeProgram()
{
    exposure = 1.f;
    compile();
    setVertices(bloomCorners);
}

void BloomCompositeProgram::define()
{
    auto curve = declareToneCurve(*this, ToneCurve::KhronosNeutral);

    auto corner = vertexInput(&BloomCornerVertex::position);
    setPosition(float4(corner, 0.f, 1.f));

    auto fragment = fragmentCoordinate();
    auto hdr = load(sceneImage, toInt(fragment.xy()), 0).xyz();
    auto glowing = composeBloom(bloom, hdr, fragment);

    setFragment(float4(applyToneCurve(curve, max(glowing * exposure, 0.f)), 1.f));
}

void BloomCompositeProgram::draw(GPU::RenderPass& pass)
{
    pass.draw(*this);
}
} // namespace BlenderSupport::Blocks
