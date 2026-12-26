#pragma once

#include <span>

#include "engine/mesh.h"

namespace game {

// A lump of clay: a ball, or a rounded stick if its two ends differ.
struct Lump {
  engine::Vec3 from;
  engine::Vec3 to;
  float from_radius = 1;
  float to_radius = 1;
  engine::Vec3 color;
  bool blends = true;  // Whether it melts into its neighbors, as muscles do, or
                       // keeps a sharp edge, like an eye.
};

// Makes one smooth surface around all the lumps. `detail` is the size of its
// triangles, and `softness` how far apart lumps start to melt together.
engine::Mesh sculpt(std::span<const Lump> lumps, float detail, float softness);

}  // namespace game
