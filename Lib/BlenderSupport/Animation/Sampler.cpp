#include "Sampler.h"

#include <algorithm>

namespace BlenderSupport
{
namespace
{
enum class KeyPart
{
    InTangent,
    Value,
    OutTangent
};

struct KeyframeSpan
{
    int from = 0;
    int to = 0;
    float amount = 0.f;
    float duration = 0.f;
};

bool isCubic(const AnimationSampler& sampler)
{
    return sampler.interpolation == Interpolation::CubicSpline;
}

bool hasKeys(const AnimationSampler& sampler)
{
    auto partsPerKey = isCubic(sampler) ? 3 : 1;
    auto needed = static_cast<std::size_t>(sampler.times.size())
                  * static_cast<std::size_t>(partsPerKey)
                  * static_cast<std::size_t>(sampler.components);

    return sampler.components > 0 && !sampler.times.empty()
           && sampler.values.getSize() >= needed;
}

KeyframeSpan locate(const Vector<float>& times, float time)
{
    auto last = times.size() - 1;

    if (time <= times.front())
        return {};

    if (time >= times.back())
        return {last, last};

    auto next = std::upper_bound(times.begin(), times.end(), time);
    auto to = static_cast<int>(next - times.begin());
    auto from = to - 1;
    auto duration = times[to] - times[from];
    auto amount = duration > 0.f ? (time - times[from]) / duration : 0.f;

    return {from, to, amount, duration};
}

float keyComponent(const AnimationSampler& sampler,
                   int key,
                   KeyPart part,
                   int component)
{
    auto slot = isCubic(sampler) ? key * 3 + static_cast<int>(part) : key;
    return sampler.values[slot * sampler.components + component];
}

float hermite(const AnimationSampler& sampler,
              const KeyframeSpan& span,
              int component)
{
    auto s = span.amount;
    auto s2 = s * s;
    auto s3 = s2 * s;
    auto fromValue = keyComponent(sampler, span.from, KeyPart::Value, component);
    auto fromOut = keyComponent(sampler, span.from, KeyPart::OutTangent, component);
    auto toValue = keyComponent(sampler, span.to, KeyPart::Value, component);
    auto toIn = keyComponent(sampler, span.to, KeyPart::InTangent, component);

    return (2.f * s3 - 3.f * s2 + 1.f) * fromValue
           + span.duration * (s3 - 2.f * s2 + s) * fromOut
           + (-2.f * s3 + 3.f * s2) * toValue + span.duration * (s3 - s2) * toIn;
}

float interpolate(const AnimationSampler& sampler,
                  const KeyframeSpan& span,
                  int component)
{
    auto from = keyComponent(sampler, span.from, KeyPart::Value, component);

    if (span.from == span.to || sampler.interpolation == Interpolation::Step)
        return from;

    if (isCubic(sampler))
        return hermite(sampler, span, component);

    auto to = keyComponent(sampler, span.to, KeyPart::Value, component);
    return from + (to - from) * span.amount;
}

Quat keyRotation(const AnimationSampler& sampler, int key)
{
    auto component = [&](int index)
    { return keyComponent(sampler, key, KeyPart::Value, index); };

    return {component(0), component(1), component(2), component(3)};
}
} // namespace

float samplerDuration(const AnimationSampler& sampler)
{
    return sampler.times.empty() ? 0.f : sampler.times.back();
}

float animationDuration(const Animation& animation)
{
    auto duration = 0.f;

    for (const auto& sampler: animation.samplers)
        duration = std::max(duration, samplerDuration(sampler));

    return duration;
}

Vector<float> sampleComponents(const AnimationSampler& sampler, float time)
{
    auto result = Vector<float> {};
    result.resize(std::max(sampler.components, 0), 0.f);

    if (!hasKeys(sampler))
        return result;

    auto span = locate(sampler.times, time);

    for (int i = 0; i < sampler.components; ++i)
        result[i] = interpolate(sampler, span, i);

    return result;
}

Vec3 sampleVec3(const AnimationSampler& sampler, float time)
{
    auto values = sampleComponents(sampler, time);
    auto result = Vec3 {};

    for (int i = 0; i < std::min(values.size(), 3); ++i)
        result[i] = values[i];

    return result;
}

Quat sampleRotation(const AnimationSampler& sampler, float time)
{
    if (sampler.components != 4 || !hasKeys(sampler))
        return {};

    auto span = locate(sampler.times, time);

    if (sampler.interpolation == Interpolation::Linear && span.from != span.to)
    {
        return normalize(slerp(keyRotation(sampler, span.from),
                               keyRotation(sampler, span.to),
                               span.amount));
    }

    auto values = sampleComponents(sampler, time);
    return normalize(Quat {values[0], values[1], values[2], values[3]});
}
} // namespace BlenderSupport
