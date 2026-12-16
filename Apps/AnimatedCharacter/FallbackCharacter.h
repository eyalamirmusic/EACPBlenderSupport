#pragma once

#include <BlenderSupport/BlenderSupport.h>

namespace AnimatedCharacterDemo
{
// A skinned strip on a three-joint chain with two clips, "Bend" and "Wave",
// shown when no character file is given and the Khronos samples are absent.
BlenderSupport::Model makeFallbackCharacter();
} // namespace AnimatedCharacterDemo
