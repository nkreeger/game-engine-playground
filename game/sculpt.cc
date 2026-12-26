#include "game/sculpt.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace game {
namespace {

using engine::Vec3;

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// How far a point is from the lump's surface; negative on the inside.
float distance_to(const Lump& lump, Vec3 point) {
  const Vec3 along = lump.to - lump.from;
  const float length = dot(along, along);
  const float t =
      length > 0 ? std::clamp(dot(point - lump.from, along) / length, 0.0f, 1.0f)
                 : 0;
  const Vec3 offset = point - (lump.from + along * t);
  return std::sqrt(dot(offset, offset)) -
         std::lerp(lump.from_radius, lump.to_radius, t);
}

// The nearest of all lumps. Where two are about equally near, subtract a little
// extra, which fills the crease between them. That is the whole trick.
float distance_to(std::span<const Lump> lumps, Vec3 point, float softness) {
  float nearest = 1e9f;
  for (const Lump& lump : lumps) {
    const float d = distance_to(lump, point);
    const float mix =
        lump.blends ? std::max(softness - std::abs(d - nearest), 0.0f) : 0;
    nearest = std::min(d, nearest) - mix * mix / (4 * softness);
  }
  return nearest;
}

Vec3 color_at(std::span<const Lump> lumps, Vec3 point) {
  float nearest = 1e9f;
  for (const Lump& lump : lumps) {
    nearest = std::min(nearest, distance_to(lump, point));
  }
  Vec3 sum;
  float total = 0;
  for (const Lump& lump : lumps) {
    const float d = distance_to(lump, point) - nearest;
    if (!lump.blends && d > 0) continue;
    const float weight = std::exp(-d * (lump.blends ? 2.0f : 0.0f));
    if (!lump.blends) return lump.color;
    sum = sum + lump.color * weight;
    total += weight;
  }
  return sum * (1 / total);
}

}  // namespace

// Known as surface nets. Cut space into small cells and measure the distance at
// their corners. Where a cell has corners both inside and outside, the surface
// passes through it, so put one vertex there. Then connect neighboring cells.
engine::Mesh sculpt(std::span<const Lump> lumps, float detail, float softness) {
  Vec3 low{1e9f, 1e9f, 1e9f};
  Vec3 high{-1e9f, -1e9f, -1e9f};
  for (const Lump& lump : lumps) {
    const auto include = [&](Vec3 center, float radius) {
      const float r = radius + softness + 2 * detail;
      low = {std::min(low.x, center.x - r), std::min(low.y, center.y - r),
             std::min(low.z, center.z - r)};
      high = {std::max(high.x, center.x + r), std::max(high.y, center.y + r),
              std::max(high.z, center.z + r)};
    };
    include(lump.from, lump.from_radius);
    include(lump.to, lump.to_radius);
  }
  const auto steps = [&](float size) {
    return static_cast<int>(std::ceil(size / detail)) + 1;
  };
  const std::array<int, 3> size{steps(high.x - low.x), steps(high.y - low.y),
                                steps(high.z - low.z)};
  const auto index = [&](int x, int y, int z) {
    return static_cast<std::size_t>((z * size[1] + y) * size[0] + x);
  };
  const auto position = [&](int x, int y, int z) {
    return low + Vec3{static_cast<float>(x), static_cast<float>(y),
                      static_cast<float>(z)} *
                     detail;
  };

  std::vector<float> distances(index(0, 0, size[2]));
  for (int z = 0; z < size[2]; ++z) {
    for (int y = 0; y < size[1]; ++y) {
      for (int x = 0; x < size[0]; ++x) {
        distances[index(x, y, z)] =
            distance_to(lumps, position(x, y, z), softness);
      }
    }
  }

  engine::Mesh mesh;
  std::vector<std::uint32_t> vertex_of(distances.size());
  for (int z = 0; z + 1 < size[2]; ++z) {
    for (int y = 0; y + 1 < size[1]; ++y) {
      for (int x = 0; x + 1 < size[0]; ++x) {
        // The average of all places where the surface crosses an edge of the cell.
        Vec3 sum;
        int crossings = 0;
        for (int corner = 0; corner < 8; ++corner) {
          for (const int axis : {1, 2, 4}) {
            if (corner & axis) continue;
            const auto at = [&](int c) {
              return std::array<int, 3>{x + (c & 1), y + (c >> 1 & 1),
                                        z + (c >> 2 & 1)};
            };
            const auto a = at(corner);
            const auto b = at(corner | axis);
            const float da = distances[index(a[0], a[1], a[2])];
            const float db = distances[index(b[0], b[1], b[2])];
            if ((da < 0) == (db < 0)) continue;
            const Vec3 pa = position(a[0], a[1], a[2]);
            const Vec3 pb = position(b[0], b[1], b[2]);
            sum = sum + pa + (pb - pa) * (da / (da - db));
            ++crossings;
          }
        }
        if (crossings == 0) continue;

        const Vec3 point = sum * (1 / static_cast<float>(crossings));
        // The surface faces the way in which the distance grows fastest.
        const float e = detail * 0.5f;
        const auto change = [&](Vec3 step) {
          return distance_to(lumps, point + step, softness) -
                 distance_to(lumps, point - step, softness);
        };
        Vec3 normal{change({e, 0, 0}), change({0, e, 0}), change({0, 0, e})};
        normal = normal * (1 / std::max(std::sqrt(dot(normal, normal)), 1e-6f));
        vertex_of[index(x, y, z)] =
            static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back({point, normal, color_at(lumps, point)});
      }
    }
  }

  // Four cells meet at every edge that crosses the surface. Join their vertices.
  for (int z = 1; z + 1 < size[2]; ++z) {
    for (int y = 1; y + 1 < size[1]; ++y) {
      for (int x = 1; x + 1 < size[0]; ++x) {
        const bool inside = distances[index(x, y, z)] < 0;
        const auto join = [&](std::size_t end, std::size_t a, std::size_t b,
                              std::size_t c, std::size_t d) {
          if (inside == (distances[end] < 0)) return;
          for (const std::size_t cell : {a, b, c, b, d, c}) {
            mesh.indices.push_back(vertex_of[cell]);
          }
        };
        join(index(x + 1, y, z), index(x, y - 1, z - 1), index(x, y, z - 1),
             index(x, y - 1, z), index(x, y, z));
        join(index(x, y + 1, z), index(x - 1, y, z - 1), index(x, y, z - 1),
             index(x - 1, y, z), index(x, y, z));
        join(index(x, y, z + 1), index(x - 1, y - 1, z), index(x, y - 1, z),
             index(x - 1, y, z), index(x, y, z));
      }
    }
  }
  return mesh;
}

}  // namespace game
