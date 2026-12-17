#pragma once

#include "HdrImage.h"

#include <string>

namespace BlenderSupport
{
// A colourless studio: a soft overhead gradient, a darker floor and two soft
// boxes (a key from the front right, a weaker fill from the back left), so
// materials read true and metals have something to reflect when a file brings
// no environment. Equirectangular, twice as wide as tall.
HdrImage makeNeutralEnvironment(int height = 128);

// A uniform white environment of radiance 1: under it a white Lambertian
// surface reflects exactly 1, the furnace test for energy conservation.
HdrImage makeWhiteFurnaceEnvironment();

struct NamedEnvironment
{
    std::string name;
    HdrImage image;
};

// The environments that need no file: "Studio" (makeNeutralEnvironment) and
// "White furnace".
Vector<NamedEnvironment> builtInEnvironments();
} // namespace BlenderSupport
