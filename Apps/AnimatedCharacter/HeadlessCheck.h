#pragma once

#include <eacp/Core/Utils/FilePath.h>

#include <optional>

namespace AnimatedCharacterDemo
{
// Renders the character at its rest pose, at known times of startClip (the
// first clip when out of range), midway through a crossfade into the clip
// after it and with the skeleton
// overlay, prints what each frame covers and returns 0 when every frame
// stays inside its pose's projected bounds, the animated frames differ from
// the rest pose and the overlay draws. Writes the frames as PNGs into
// saveDirectory when one is given.
int runCheck(const std::optional<eacp::FilePath>& file,
             const std::optional<eacp::FilePath>& saveDirectory,
             int startClip);
} // namespace AnimatedCharacterDemo
