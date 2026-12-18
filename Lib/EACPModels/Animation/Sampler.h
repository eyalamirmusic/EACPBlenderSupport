#pragma once

#include "../Model/Animation.h"

namespace EACPModels
{
float samplerDuration(const AnimationSampler& sampler);
float animationDuration(const Animation& animation);

Vector<float> sampleComponents(const AnimationSampler& sampler, float time);
Vec3 sampleVec3(const AnimationSampler& sampler, float time);
Quat sampleRotation(const AnimationSampler& sampler, float time);
} // namespace EACPModels
