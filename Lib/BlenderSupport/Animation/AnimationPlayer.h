#pragma once

#include "Pose.h"

#include <string>

namespace BlenderSupport
{
class AnimationPlayer
{
public:
    explicit AnimationPlayer(const Model& model);

    void play(int clipIndex);
    void crossfadeTo(int clipIndex, float durationSeconds);

    void pause();
    void resume();
    void togglePlaying();
    bool isPlaying() const;

    void setSpeed(float newSpeed);
    float getSpeed() const;

    void setLooping(bool shouldLoop);
    bool isLooping() const;

    void setTime(float seconds);
    float getTime() const;

    int getClip() const;
    float getClipDuration(int clipIndex) const;

    bool isCrossfading() const;
    float getCrossfadeAmount() const;

    void update(float deltaSeconds);

    Pose evaluate(const Model& model) const;

private:
    struct ClipState
    {
        int clip = -1;
        float time = 0.f;
    };

    float wrapped(const ClipState& state, float time) const;
    Pose clipPose(const Model& model, const ClipState& state) const;

    Vector<float> durations;
    ClipState current;
    ClipState previous;
    float fadeDuration = 0.f;
    float fadeElapsed = 0.f;
    float speed = 1.f;
    bool looping = true;
    bool playing = false;
};

// The clip's name, "Clip <n>" (counted from 1) for an unnamed one, or "(none)"
// when the index is out of range.
std::string clipDisplayName(const Model& model, int clip);
} // namespace BlenderSupport
