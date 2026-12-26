#pragma once

#include "engine/mesh.h"

namespace game {

// The look of the map as a landscape. Positions are on the map, with y pointing
// towards the viewer; the meshes are in the 3D world, where that is -z.
//
// The rules still use square tiles. Here their edges are rounded off, staying
// close enough that nothing seems to walk on water.

// How high the ground is, which goes below 0 in ponds.
float ground_height(float x, float y);

inline constexpr float kWaterLevel = -5;

engine::Mesh make_ground();
engine::Mesh make_water();
engine::Mesh make_grass();
engine::Mesh make_flowers();

}  // namespace game
