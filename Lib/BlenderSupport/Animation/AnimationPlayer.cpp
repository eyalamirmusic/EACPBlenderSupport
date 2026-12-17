#include "AnimationPlayer.h"

#include "Sampler.h"

#include <eacp/Core/Utils/Format.h>

#include <algorithm>
#include <cmath>

namespace BlenderSupport
{
AnimationPlayer::AnimationPlayer(const Model& model)
{
    for (const auto& animation: model.animations)
        durations.add(animationDuration(animation));

    current.clip = durations.empty() ? -1 : 0;
}

void AnimationPlayer::play(int clipIndex)
{
    current = {clipIndex, 0.f};
    previous = {};
    fadeDuration = 0.f;
    fadeElapsed = 0.f;
    playing = true;
}

void AnimationPlayer::crossfadeTo(int clipIndex, float durationSeconds)
{
    if (durationSeconds <= 0.f || current.clip < 0)
    {
        play(clipIndex);
        return;
    }

    previous = current;
    current = {clipIndex, 0.f};
    fadeDuration = durationSeconds;
    fadeElapsed = 0.f;
    playing = true;
}

void AnimationPlayer::pause()
{
    playing = false;
}

void AnimationPlayer::resume()
{
    playing = true;
}

bool AnimationPlayer::isPlaying() const
{
    return playing;
}

void AnimationPlayer::togglePlaying()
{
    playing = !playing;
}

void AnimationPlayer::setSpeed(float newSpeed)
{
    speed = newSpeed;
}

float AnimationPlayer::getSpeed() const
{
    return speed;
}

void AnimationPlayer::setLooping(bool shouldLoop)
{
    looping = shouldLoop;
}

bool AnimationPlayer::isLooping() const
{
    return looping;
}

void AnimationPlayer::setTime(float seconds)
{
    current.time = wrapped(current, seconds);
}

float AnimationPlayer::getTime() const
{
    return current.time;
}

int AnimationPlayer::getClip() const
{
    return current.clip;
}

float AnimationPlayer::getClipDuration(int clipIndex) const
{
    if (clipIndex < 0 || clipIndex >= durations.size())
        return 0.f;

    return durations[clipIndex];
}

bool AnimationPlayer::isCrossfading() const
{
    return previous.clip >= 0;
}

float AnimationPlayer::getCrossfadeAmount() const
{
    if (!isCrossfading())
        return 1.f;

    return std::clamp(fadeElapsed / fadeDuration, 0.f, 1.f);
}

void AnimationPlayer::update(float deltaSeconds)
{
    if (!playing)
        return;

    auto step = deltaSeconds * speed;
    current.time = wrapped(current, current.time + step);

    if (!isCrossfading())
        return;

    previous.time = wrapped(previous, previous.time + step);
    fadeElapsed += std::abs(deltaSeconds);

    if (fadeElapsed >= fadeDuration)
        previous = {};
}

Pose AnimationPlayer::evaluate(const Model& model) const
{
    auto target = clipPose(model, current);

    if (!isCrossfading())
        return target;

    return blendPoses(clipPose(model, previous), target, getCrossfadeAmount());
}

float AnimationPlayer::wrapped(const ClipState& state, float time) const
{
    auto duration = getClipDuration(state.clip);

    if (duration <= 0.f)
        return 0.f;

    if (!looping)
        return std::clamp(time, 0.f, duration);

    auto result = std::fmod(time, duration);
    return result < 0.f ? result + duration : result;
}

Pose AnimationPlayer::clipPose(const Model& model, const ClipState& state) const
{
    if (state.clip < 0 || state.clip >= model.animations.size())
        return restPose(model);

    return animatedPose(model, model.animations[state.clip], state.time);
}

std::string clipDisplayName(const Model& model, int clip)
{
    if (clip < 0 || clip >= model.animations.size())
        return "(none)";

    const auto& name = model.animations[clip].name;
    return name.empty() ? eacp::Strings::format("Clip {}", clip + 1) : name;
}
} // namespace BlenderSupport
