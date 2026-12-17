#pragma once

#include "../Model/Model.h"

#include <optional>
#include <string_view>

namespace BlenderSupport
{
// A node of the default scene where the model's rest pose puts it: world is
// its world matrix, and position, rotation and scale that matrix taken
// apart. Blender's empties come through as markers, their custom
// properties in extras.
struct Marker
{
    std::string name;
    int nodeIndex = -1;
    Mat4 world;
    Vec3 position;
    Quat rotation;
    Vec3 scale {1, 1, 1};
    Extras extras;
};

// The default scene's node with this name, a marker or not.
std::optional<Marker> findMarker(const Model& model, std::string_view name);

// The default scene's empties: nodes with no mesh, camera, light or skin
// that are neither a skin's joint or skeleton nor a collision volume.
Vector<Marker> findMarkers(const Model& model);

// The empties whose names start with prefix ("Spot." finds "Spot.Ridge").
Vector<Marker> findMarkersWithPrefix(const Model& model, std::string_view prefix);
} // namespace BlenderSupport
