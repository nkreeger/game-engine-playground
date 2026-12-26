#pragma once

#include <cstdint>
#include <vector>

#include "engine/view3d.h"

namespace engine {

struct MeshVertex {
  Vec3 position;
  Vec3 normal;     // Which way the surface faces here. Length 1.
  Vec3 color;      // 0 to 1, as you'd pick it in a paint program.
  float sway = 0;  // How far the wind moves it. For water: its opacity.
};

// A 3D shape: corners, and which three of them make up each triangle. Triangles
// are visible from both sides, so the order of their corners doesn't matter.
struct Mesh {
  std::vector<MeshVertex> vertices;
  std::vector<std::uint32_t> indices;
};

enum class Surface { kSolid, kWater };

// How a mesh reacts to light.
struct Material {
  Surface surface = Surface::kSolid;
  float grain = 0;       // Random variation in brightness, from 0 to 1...
  float grain_size = 1;  // ...and how large the spots are.
  float shine = 0;       // Strength of the sun's reflection.
  float glow = 0;        // Light of its own, whatever falls on it.
  bool two_sided = false;  // For thin sheets: light each side separately.
  bool casts_shadow = true;
  bool catches_snow = false;  // On the parts that face up, when it is winter.
};

// A ticket for a mesh that the engine owns, like TextureId.
enum class MeshId : int {};

}  // namespace engine
