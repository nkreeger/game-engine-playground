#pragma once

#include "engine/mesh.h"
#include "game/map.h"

namespace game {

// The look of a map as a landscape. Positions are on the map, with y pointing
// towards the viewer; the meshes are in the 3D world, where that is -z.
//
// The rules still use square tiles. Here their edges are rounded off, staying
// close enough that nothing seems to walk on water.

// How high the ground is, which goes below 0 in ponds.
float ground_height(const Map& map, float x, float y);

inline constexpr float kWaterLevel = -5;

engine::Mesh make_ground(const Map& map);
engine::Mesh make_water(const Map& map);
engine::Mesh make_grass(const Map& map);
engine::Mesh make_flowers(const Map& map);

}  // namespace game
