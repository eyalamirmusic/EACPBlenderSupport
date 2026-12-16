#pragma once

#include "HdrImage.h"

namespace BlenderSupport
{
// A colourless studio: a soft overhead gradient, a darker floor and two soft
// boxes (a key from the front right, a weaker fill from the back left), so
// materials read true and metals have something to reflect when a file brings
// no environment. Equirectangular, twice as wide as tall.
HdrImage makeNeutralEnvironment(int height = 128);
} // namespace BlenderSupport
