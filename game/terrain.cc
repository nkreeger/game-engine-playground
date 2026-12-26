#include "game/terrain.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "game/map.h"
#include "game/noise.h"

namespace game {
namespace {

using engine::Vec3;

// How far the ground continues past the edges of the map, so that the camera
// never sees where it ends.
constexpr float kBeyondSides = 700;
constexpr float kBeyondNorth = 1000;
constexpr float kBeyondSouth = 250;

Vec3 mix(Vec3 a, Vec3 b, float t) {
  return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), std::lerp(a.z, b.z, t)};
}

float smoothstep(float low, float high, float x) {
  const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

// 1 in the middle of a tile of this kind, 0 in the middle of any other, and
// blended in between. The line where it is 0.5 is the tile's edge, with its
// corners rounded off.
float amount_of(const Map& map, char kind, float x, float y) {
  const float tile_x = x / kTile - 0.5f;
  const float tile_y = y / kTile - 0.5f;
  const int column = static_cast<int>(std::floor(tile_x));
  const int row = static_cast<int>(std::floor(tile_y));
  const auto at = [&map, kind](int c, int r) {
    if (c < 0 || c >= map.columns() || r < 0 || r >= map.rows()) return 0.0f;
    return map.at(c, r) == kind ? 1.0f : 0.0f;
  };
  const float tx = tile_x - static_cast<float>(column);
  const float ty = tile_y - static_cast<float>(row);
  return std::lerp(std::lerp(at(column, row), at(column + 1, row), tx),
                   std::lerp(at(column, row + 1), at(column + 1, row + 1), tx),
                   ty);
}

// Paths fray a little at the edges.
float path_amount(const Map& map, float x, float y) {
  const float fray = (smooth_noise(x / 14, y / 14, 3) - 0.5f) * 0.45f;
  return smoothstep(0.35f, 0.65f, amount_of(map, ':', x, y) + fray);
}

Vec3 grass_color(float x, float y) {
  constexpr Vec3 kLush{0.27f, 0.41f, 0.14f};
  constexpr Vec3 kDry{0.50f, 0.50f, 0.23f};
  const float patches = 0.65f * smooth_noise(x / 170, y / 170, 5) +
                        0.35f * smooth_noise(x / 45, y / 45, 6);
  return mix(kLush, kDry, smoothstep(0.35f, 0.85f, patches));
}

Vec3 to_world(float x, float y, float height) { return {x, height, -y}; }

}  // namespace

float ground_height(const Map& map, float x, float y) {
  const float bumps = (smooth_noise(x / 90, y / 90, 1) - 0.5f) * 6;
  const float pond = smoothstep(0.42f, 1.0f, amount_of(map, '~', x, y));
  return bumps * (1 - pond) - 2 * path_amount(map, x, y) - 34 * pond;
}

engine::Mesh make_ground(const Map& map) {
  constexpr float kStep = 8;
  const int columns =
      static_cast<int>((map.size().x + 2 * kBeyondSides) / kStep) + 1;
  const int rows =
      static_cast<int>((map.size().y + kBeyondNorth + kBeyondSouth) / kStep) + 1;

  engine::Mesh mesh;
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      const float x = static_cast<float>(column) * kStep - kBeyondSides;
      const float y = static_cast<float>(row) * kStep - kBeyondNorth;
      const float height = ground_height(map, x, y);
      // The slope tells which way the ground faces.
      const float slope_x =
          ground_height(map, x + 2, y) - ground_height(map, x - 2, y);
      const float slope_y =
          ground_height(map, x, y + 2) - ground_height(map, x, y - 2);
      const float length = std::sqrt(slope_x * slope_x + slope_y * slope_y + 16);

      constexpr Vec3 kDirt{0.56f, 0.44f, 0.31f};
      constexpr Vec3 kMud{0.33f, 0.28f, 0.19f};
      constexpr Vec3 kForestFloor{0.27f, 0.27f, 0.14f};
      Vec3 color = grass_color(x, y);
      // Between the blades it's darker than on top of them.
      color = {color.x * 0.8f, color.y * 0.8f, color.z * 0.8f};
      color = mix(color, kDirt, path_amount(map, x, y));
      color = mix(color, kForestFloor, amount_of(map, 'T', x, y) * 0.7f);
      color = mix(color, kMud,
                  smoothstep(0.32f, 0.5f, amount_of(map, '~', x, y)));
      mesh.vertices.push_back({to_world(x, y, height),
                               {-slope_x / length, 4 / length, slope_y / length},
                               color});
    }
  }
  for (int row = 0; row + 1 < rows; ++row) {
    for (int column = 0; column + 1 < columns; ++column) {
      const auto a = static_cast<std::uint32_t>(row * columns + column);
      const auto below = a + static_cast<std::uint32_t>(columns);
      for (const auto i : {a, a + 1, below, a + 1, below + 1, below}) {
        mesh.indices.push_back(i);
      }
    }
  }
  return mesh;
}

// A flat sheet over every pond tile and its neighbors. The ground pokes through it
// where it is higher, and that is what draws the shoreline.
engine::Mesh make_water(const Map& map) {
  constexpr Vec3 kDeep{0.10f, 0.25f, 0.27f};
  constexpr Vec3 kShallow{0.30f, 0.42f, 0.36f};
  constexpr int kSteps = 4;  // Per tile.
  engine::Mesh mesh;
  for (int row = 0; row < map.rows(); ++row) {
    for (int column = 0; column < map.columns(); ++column) {
      bool near_water = false;
      for (int r = std::max(row - 1, 0); r <= std::min(row + 1, map.rows() - 1); ++r) {
        for (int c = std::max(column - 1, 0);
             c <= std::min(column + 1, map.columns() - 1); ++c) {
          near_water |= map.at(c, r) == '~';
        }
      }
      if (!near_water) continue;
      const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
      for (int j = 0; j <= kSteps; ++j) {
        for (int i = 0; i <= kSteps; ++i) {
          const float x =
              (static_cast<float>(column) + static_cast<float>(i) / kSteps) * kTile;
          const float y =
              (static_cast<float>(row) + static_cast<float>(j) / kSteps) * kTile;
          const float depth =
              std::clamp((kWaterLevel - ground_height(map, x, y)) / 24, 0.0f, 1.0f);
          mesh.vertices.push_back({to_world(x, y, kWaterLevel),
                                   {0, 1, 0},
                                   mix(kShallow, kDeep, depth),
                                   0.35f + 0.6f * depth});
        }
      }
      for (std::uint32_t j = 0; j < kSteps; ++j) {
        for (std::uint32_t i = 0; i < kSteps; ++i) {
          const std::uint32_t a = first + j * (kSteps + 1) + i;
          const std::uint32_t b = a + kSteps + 1;
          for (const auto v : {a, a + 1, b, a + 1, b + 1, b}) {
            mesh.indices.push_back(v);
          }
        }
      }
    }
  }
  return mesh;
}

// Each blade is a single thin triangle, dark at the root and light at the tip.
engine::Mesh make_grass(const Map& map) {
  constexpr float kSpacing = 3.6f;
  constexpr float kMargin = 160;  // Grass beyond this would be hidden by trees.
  engine::Mesh mesh;
  const int columns = static_cast<int>((map.size().x + 2 * kMargin) / kSpacing);
  const int rows = static_cast<int>((map.size().y + kMargin) / kSpacing);
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      const auto random = [&](int salt) { return random_at(column, row, salt); };
      const float x =
          (static_cast<float>(column) + random(10)) * kSpacing - kMargin;
      const float y = (static_cast<float>(row) + random(11)) * kSpacing - kMargin;
      if (path_amount(map, x, y) > random(12) || amount_of(map, '~', x, y) > 0.44f) {
        continue;
      }
      const float clump = smooth_noise(x / 26, y / 26, 13);
      const float height = 3 + 6 * clump * (0.6f + 0.8f * random(14));
      const float angle = random(15) * 6.2832f;
      const float half_x = std::cos(angle) * 0.75f;
      const float half_z = std::sin(angle) * 0.75f;
      const float lean_x = (random(16) - 0.5f) * height * 0.8f;
      const float lean_z = (random(17) - 0.5f) * height * 0.8f;

      Vec3 color = grass_color(x, y);
      const float shade = 0.85f + 0.4f * random(18);
      color = {color.x * shade, color.y * shade, color.z * shade};
      const Vec3 dark{color.x * 0.6f, color.y * 0.6f, color.z * 0.6f};
      const Vec3 light{color.x * 1.25f, color.y * 1.25f, color.z * 1.15f};
      const Vec3 root = to_world(x, y, ground_height(map, x, y) - 0.5f);
      // Blades face mostly up as far as light is concerned, like the lawn they
      // form. With their true normals, grass turns into dark and light noise.
      const Vec3 normal{lean_x / height * 0.5f, 0.95f, lean_z / height * 0.5f};
      const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
      mesh.vertices.push_back(
          {{root.x - half_x, root.y, root.z - half_z}, normal, dark});
      mesh.vertices.push_back(
          {{root.x + half_x, root.y, root.z + half_z}, normal, dark});
      mesh.vertices.push_back(
          {{root.x + lean_x, root.y + height, root.z + lean_z},
           normal, light, height * 0.13f});
      for (std::uint32_t i = 0; i < 3; ++i) mesh.indices.push_back(first + i);
    }
  }
  return mesh;
}

// Little rosettes of five petals, scattered over the flower tiles.
engine::Mesh make_flowers(const Map& map) {
  constexpr std::array<Vec3, 4> kColors{{{0.93f, 0.90f, 0.84f},
                                         {0.85f, 0.25f, 0.22f},
                                         {0.93f, 0.76f, 0.22f},
                                         {0.60f, 0.45f, 0.80f}}};
  engine::Mesh mesh;
  for (int row = 0; row < map.rows(); ++row) {
    for (int column = 0; column < map.columns(); ++column) {
      if (map.at(column, row) != '*') continue;
      for (int i = 0; i < 22; ++i) {
        const auto random = [&](int salt) {
          return random_at(column * 64 + i, row, salt);
        };
        const float x = (static_cast<float>(column) + random(20) * 1.3f) * kTile;
        const float y = (static_cast<float>(row) + random(21) * 1.3f) * kTile;
        if (path_amount(map, x, y) > 0.3f) continue;
        const Vec3 center =
            to_world(x, y, ground_height(map, x, y) + 7 + 3 * random(22));
        const Vec3 color = kColors[static_cast<std::size_t>(random(23) * 3.99f)];
        const float size = 1.7f + random(24);
        for (int petal = 0; petal < 5; ++petal) {
          const auto edge = [&](float turn) -> Vec3 {
            const float angle = (static_cast<float>(petal) + turn) * 1.2566f;
            return {center.x + size * std::cos(angle), center.y + 0.6f,
                    center.z + size * std::sin(angle)};
          };
          const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
          mesh.vertices.push_back(
              {center, {0, 1, 0}, {0.85f, 0.65f, 0.2f}, 0.9f});
          mesh.vertices.push_back({edge(0), {0, 1, 0}, color, 0.9f});
          mesh.vertices.push_back({edge(0.8f), {0, 1, 0}, color, 0.9f});
          for (std::uint32_t v = 0; v < 3; ++v) mesh.indices.push_back(first + v);
        }
      }
    }
  }
  return mesh;
}

}  // namespace game
