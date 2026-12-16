#pragma once

#include <eacp/Core/Utils/FilePath.h>

#include <optional>

namespace LitSceneDemo
{
// Renders the scene headlessly and returns 0 when: the fly-through frames
// show the room and move, turning shadows on only darkens the picture and
// darkens a visible part of it, every shadow-casting light darkens something
// on its own, and the emissive panel shows. Writes the frames as PNGs into
// saveDirectory when one is given.
int runCheck(const std::optional<eacp::FilePath>& file,
             const std::optional<eacp::FilePath>& saveDirectory);
} // namespace LitSceneDemo
