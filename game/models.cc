#include "game/models.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "game/noise.h"
#include "game/sculpt.h"

namespace game {
namespace {

using engine::Mesh;
using engine::Vec3;

constexpr Vec3 kLiver{0.21f, 0.13f, 0.10f};
constexpr Vec3 kDarkLiver{0.16f, 0.095f, 0.075f};
constexpr Vec3 kWhite{0.80f, 0.78f, 0.75f};
constexpr Vec3 kBlack{0.05f, 0.04f, 0.04f};

Vec3 mix(Vec3 a, Vec3 b, float t) {
  return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), std::lerp(a.z, b.z, t)};
}

// The same lump on both sides of the body.
void add_pair(std::vector<Lump>& lumps, Lump lump) {
  lumps.push_back(lump);
  lump.from.z = -lump.from.z;
  lump.to.z = -lump.to.z;
  lumps.push_back(lump);
}

// Spec's coat. Painting it onto the finished shape, rather than coloring the lumps,
// allows sharp edges and spots of any size.

// 1 inside a round spot, 0 outside. Space is cut into cells with one spot each, at a
// random place and of a random size. `amount` is the share of cells that get one.
float spots(Vec3 p, float cell, float amount, int salt) {
  const std::array<int, 3> at{static_cast<int>(std::floor(p.x / cell)),
                              static_cast<int>(std::floor(p.y / cell)),
                              static_cast<int>(std::floor(p.z / cell))};
  float cover = 0;
  for (int i = 0; i < 27; ++i) {
    const std::array<int, 3> c{at[0] + i % 3 - 1, at[1] + i / 3 % 3 - 1,
                               at[2] + i / 9 - 1};
    const auto random = [&](int n) {
      return random_at(c[0] + 101 * c[2], c[1], salt + n);
    };
    if (random(0) > amount) continue;
    const float distance =
        std::hypot(p.x - (static_cast<float>(c[0]) + random(1)) * cell,
                   p.y - (static_cast<float>(c[1]) + random(2)) * cell,
                   p.z - (static_cast<float>(c[2]) + random(3)) * cell);
    const float radius = cell * (0.2f + 0.28f * random(4));
    cover = std::max(cover, std::clamp((radius - distance) / 0.25f + 0.5f, 0.0f, 1.0f));
  }
  return cover;
}

// 1 inside a large patch, 0 outside, with a slightly wobbly edge.
float patch(Vec3 p, Vec3 center, Vec3 radius) {
  const float distance =
      std::hypot((p.x - center.x) / radius.x, (p.y - center.y) / radius.y,
                 (p.z - center.z) / radius.z);
  const float wobble =
      0.55f * (smooth_noise(p.x / 2.6f + p.z * 0.3f, p.y / 2.6f, 41) - 0.5f);
  return std::clamp((1 - distance + wobble) * 9 + 0.5f, 0.0f, 1.0f);
}

bool is_white(Vec3 color) { return color.x > 0.7f && color.z > 0.6f; }

void paint_body(Mesh& mesh) {
  for (engine::MeshVertex& v : mesh.vertices) {
    if (!is_white(v.color)) continue;
    const Vec3 p = v.position;
    float brown = 0;
    // A big patch over each hip, a small one on the back.
    brown = std::max(brown, patch(p, {-13.8f, 24, 4.6f}, {6.3f, 6.4f, 6}));
    brown = std::max(brown, patch(p, {-14.3f, 24, -4.6f}, {5.8f, 6.8f, 6}));
    brown = std::max(brown, patch(p, {-3.2f, 28, 1}, {2.9f, 2.4f, 2.6f}));
    // Flecks: dense over the shoulders and around the patches, few on the ribs.
    const float shoulders = std::clamp(1 - std::hypot(p.x - 9, p.y - 27) / 7, 0.0f, 1.0f);
    const float back = std::clamp(1 - std::hypot(p.x + 6, p.y - 28) / 6, 0.0f, 1.0f);
    const float low_down = std::clamp((19 - p.y) / 4, 0.0f, 1.0f);
    brown = std::max(brown, spots(p, 1.15f,
                                  0.13f + 0.45f * std::max({shoulders, back, low_down}),
                                  50));
    v.color = mix(v.color, kLiver, brown * 0.95f);
  }
}

// Legs get more speckled towards the paws, which are mostly brown.
void paint_leg(Mesh& mesh, int salt) {
  for (engine::MeshVertex& v : mesh.vertices) {
    const float down = std::clamp(-v.position.y / 14, 0.0f, 1.0f);
    v.color = mix(v.color, kLiver,
                  spots(v.position, 1.0f, 0.25f + 0.75f * down, salt) * 0.9f);
  }
}

void append(Mesh& mesh, const Mesh& other) {
  const auto offset = static_cast<std::uint32_t>(mesh.vertices.size());
  mesh.vertices.insert(mesh.vertices.end(), other.vertices.begin(),
                       other.vertices.end());
  for (const std::uint32_t i : other.indices) mesh.indices.push_back(offset + i);
}

struct Crown {
  Vec3 center;
  float radius;
};

// Foliage: hundreds of leaves on the surface of a few balls, around a dark core
// that stops you from seeing straight through.
void add_foliage(Mesh& mesh, const std::vector<Crown>& crowns, Vec3 middle,
                 int leaves_per_crown, int seed, float core_detail = 4,
                 float leaf_size = 1) {
  std::vector<Lump> core;
  for (const auto& [center, radius] : crowns) {
    core.push_back({center, center, radius * 0.86f, radius * 0.86f,
                    {0.17f, 0.25f, 0.08f}});
  }
  append(mesh, sculpt(core, core_detail, 4));

  int count = 0;
  for (const auto& [center, radius] : crowns) {
    for (int i = 0; i < leaves_per_crown; ++i) {
      ++count;
      const auto random = [&](int salt) { return random_at(count, seed, salt); };
      // Evenly spread over a sphere.
      const float up = random(1) * 2 - 1;
      const float angle = random(2) * 6.2832f;
      const float flat = std::sqrt(1 - up * up);
      const Vec3 out{flat * std::cos(angle), up, flat * std::sin(angle)};
      const float r = radius * (0.82f + 0.28f * random(3));
      const Vec3 at{center.x + out.x * r, center.y + out.y * r * 0.85f,
                    center.z + out.z * r};

      // Leaves point every which way, but take their light as part of the whole
      // crown. That gives the tree one bright and one dark side.
      Vec3 normal{at.x - middle.x + out.x * radius * 0.5f,
                  at.y - middle.y + out.y * radius * 0.5f + 5,
                  at.z - middle.z + out.z * radius * 0.5f};
      const float length = std::hypot(normal.x, normal.y, normal.z);
      normal = {normal.x / length, normal.y / length, normal.z / length};

      const float turn = random(4) * 6.2832f;
      const float tilt = (random(5) - 0.5f) * 2;
      const float size = (2.1f + 1.5f * random(6)) * leaf_size;
      const Vec3 along{std::cos(turn) * size, tilt * size, std::sin(turn) * size};
      const Vec3 across{-std::sin(turn) * size * 0.55f, (random(7) - 0.5f) * size,
                        std::cos(turn) * size * 0.55f};

      // Deeper and lower leaves get less light from the sky.
      const float exposed = 0.7f + 0.3f * std::clamp(0.5f + 0.5f * up +
                                                       random(3) - 0.5f, 0.0f, 1.0f);
      const Vec3 base = mix({0.22f, 0.36f, 0.10f}, {0.42f, 0.50f, 0.17f}, random(8));
      const Vec3 color{base.x * exposed, base.y * exposed, base.z * exposed};
      const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
      const auto corner = [&](Vec3 offset, float s) {
        mesh.vertices.push_back({{at.x + offset.x * s, at.y + offset.y * s,
                                  at.z + offset.z * s},
                                 normal, color, 0.7f});
      };
      corner(along, 1);
      corner(across, 1);
      corner(across, -1);
      corner(along, -1);
      for (const std::uint32_t v : {0u, 1u, 2u, 1u, 3u, 2u}) {
        mesh.indices.push_back(first + v);
      }
    }
  }
}

}  // namespace

// Spec, a real German shorthaired pointer: a dark liver head on a white neck, a deep
// chest, a narrow waist, and a long tail held straight out.
Mesh make_dog() {
  constexpr Vec3 kCollar{0.07f, 0.20f, 0.88f};
  constexpr Vec3 kTongue{0.88f, 0.42f, 0.46f};
  constexpr Vec3 kAmber{0.55f, 0.34f, 0.12f};
  std::vector<Lump> lumps{
      {{8.5f, 21.3f, 0}, {2, 22, 0}, 6.7f, 6.3f, kWhite},        // Chest.
      {{2, 22.6f, 0}, {-9, 24, 0}, 5.8f, 4.1f, kWhite},          // Waist.
      {{-11.5f, 23.8f, 0}, {-15, 23, 0}, 5, 4.6f, kWhite},       // Rump.
      {{10.5f, 24.5f, 0}, {16.6f, 32, 0}, 4.7f, 3.3f, kWhite},   // Neck.
      {{18.6f, 36, 0}, {21.6f, 36, 0}, 4.2f, 3.6f, kLiver},      // Head.
      {{20, 33.6f, 0}, {23, 33.4f, 0}, 2.9f, 2.4f, kLiver},      // Cheeks.
      {{23.5f, 35.2f, 0}, {30.2f, 34.2f, 0}, 2.5f, 1.8f, kLiver},   // Muzzle.
      {{22.5f, 32, 0}, {27.6f, 30.6f, 0}, 1.5f, 1, kLiver},      // Lower jaw.
      {{-18, 25.4f, 0}, {-34, 28.5f, 0}, 1.55f, 0.75f, kLiver},  // Tail.
      {{24.5f, 32.2f, 0.4f}, {28.4f, 31.4f, 0.7f}, 0.9f, 1, kTongue, false},
      {{28.4f, 31.4f, 0.7f}, {29.2f, 28.4f, 1}, 1, 1.15f, kTongue, false},
      {{13.9f, 28.5f, 0}, {14.3f, 29, 0}, 4.45f, 4.35f, kCollar, false},
      // The box on it hangs under the throat.
      {{17.6f, 25.7f, 1.4f}, {17.6f, 25.7f, -1.4f}, 1.5f, 1.5f,
       {0.80f, 0.80f, 0.78f}, false},
      {{31.6f, 34.9f, 0}, {31.8f, 34.7f, 0}, 1.15f, 1.05f, kBlack, false},
  };
  add_pair(lumps, {{-13.6f, 21.5f, 3.2f}, {-14.6f, 15, 3.7f}, 4.5f, 2.7f, kWhite});
  add_pair(lumps, {{8, 20.5f, 3.6f}, {8, 15, 3.9f}, 3.8f, 2.4f, kWhite});
  // Ears: set high, wide at the bottom.
  add_pair(lumps, {{18, 37.8f, 3.5f}, {16, 30.6f, 4.9f}, 1.5f, 2.6f, kDarkLiver, false});
  add_pair(lumps, {{22.9f, 37.1f, 2.5f}, {23, 37.1f, 2.5f}, 1.05f, 1.05f, kAmber,
                   false});
  add_pair(lumps, {{23.1f, 37.2f, 3}, {23.2f, 37.2f, 3}, 0.75f, 0.75f, kBlack,
                   false});
  Mesh mesh = sculpt(lumps, 0.42f, 2.6f);
  paint_body(mesh);
  return mesh;
}

Mesh make_dog_front_leg() {
  const std::array<Lump, 3> lumps{
      {{{0, 0, 0}, {0.3f, -7, 0}, 2.3f, 1.55f, kWhite},
       {{0.3f, -7, 0}, {0, -13.5f, 0}, 1.55f, 1.2f, kWhite},
       {{0.3f, -14.2f, 0}, {2.4f, -14.4f, 0}, 1.4f, 1.3f, kWhite}}};
  Mesh mesh = sculpt(lumps, 0.4f, 1.5f);
  paint_leg(mesh, 60);
  return mesh;
}

Mesh make_dog_hind_leg() {
  // The hock points backwards, which is what makes it look like a dog.
  const std::array<Lump, 3> lumps{
      {{{0, 0, 0}, {-3.6f, -7, 0}, 2.7f, 1.6f, kWhite},
       {{-3.6f, -7, 0}, {-2.2f, -13.5f, 0}, 1.55f, 1.2f, kWhite},
       {{-1.9f, -14.2f, 0}, {0.2f, -14.4f, 0}, 1.4f, 1.3f, kWhite}}};
  Mesh mesh = sculpt(lumps, 0.4f, 1.5f);
  paint_leg(mesh, 70);
  return mesh;
}

Mesh make_snowman(int variant) {
  constexpr Vec3 kSnow{0.80f, 0.84f, 0.90f};
  constexpr Vec3 kCoal{0.06f, 0.06f, 0.07f};
  constexpr Vec3 kCarrot{0.92f, 0.42f, 0.08f};
  constexpr Vec3 kStick{0.30f, 0.20f, 0.12f};
  constexpr Vec3 kScarf{0.80f, 0.12f, 0.12f};
  constexpr Vec3 kHat{0.12f, 0.12f, 0.16f};
  std::vector<Lump> lumps;
  const auto dot = [&](float x, float y, float z, float size, Vec3 color) {
    lumps.push_back({{x, y, z}, {x + 0.1f, y, z}, size, size, color, false});
  };
  const auto stick = [&](Vec3 from, Vec3 to, float size, Vec3 color) {
    lumps.push_back({from, to, size, size * 0.7f, color, false});
  };
  // They all face +x.
  if (variant % 3 == 0) {
    // Leaning over, cross-eyed, with a hat that is about to fall off.
    lumps.push_back({{0, 13, 0}, {0, 13, 0}, 16, 16, kSnow});
    lumps.push_back({{0, 34, 2}, {0, 34, 2}, 11.5f, 11.5f, kSnow});
    lumps.push_back({{1, 50, 5}, {1, 50, 5}, 8.5f, 8.5f, kSnow});
    // Bulging eyes, looking at the nose. We see it from above, so they sit high.
    dot(7.2f, 55.5f, 1.9f, 2.9f, {0.95f, 0.95f, 0.95f});
    dot(7.2f, 55.5f, 8.1f, 2.9f, {0.95f, 0.95f, 0.95f});
    dot(9.2f, 56.3f, 3.3f, 1.5f, kCoal);
    dot(9.2f, 56.3f, 6.7f, 1.5f, kCoal);
    lumps.push_back({{9, 51, 5}, {21, 50, 6}, 2.1f, 0.6f, kCarrot, false});
    for (int i = 0; i < 6; ++i) {  // A grin.
      const float side = -4.2f + 1.7f * static_cast<float>(i);
      dot(9.4f - 0.07f * side * side, 46.4f + 0.13f * side * side, 5 + side, 0.9f, kCoal);
    }
    for (const float y : {28.0f, 34.0f, 40.0f}) dot(11.3f, y, 2, 1.2f, kCoal);
    lumps.push_back({{0, 42.5f, 1}, {0, 42.6f, 5.5f}, 8, 8, kScarf, false});
    stick({7, 41, 7}, {11, 28, 9}, 2.2f, kScarf);
    stick({0, 37, 12}, {4, 50, 27}, 1, kStick);  // Waving.
    stick({3.5f, 48, 25}, {7, 54, 24}, 0.7f, kStick);
    stick({0, 36, -9}, {5, 24, -22}, 1, kStick);
    // Far back on its head, and slipping off to one side.
    lumps.push_back({{-5, 57, 9}, {-5.5f, 57.8f, 9.6f}, 6.8f, 6.8f, kHat, false});
    lumps.push_back({{-6, 60, 11}, {-9, 66, 15}, 4.8f, 5, kHat, false});
  } else if (variant % 3 == 1) {
    // Upside down on two sticks, with its hat on the ground next to it.
    lumps.push_back({{0, 17, 0}, {0, 17, 0}, 8, 8, kSnow});
    lumps.push_back({{0, 32, 0}, {0, 32, 0}, 11, 11, kSnow});
    lumps.push_back({{-1, 52, 1}, {-1, 52, 1}, 15, 15, kSnow});
    dot(7.4f, 14, -3, 1.2f, kCoal);
    dot(7.4f, 14, 3, 1.2f, kCoal);
    lumps.push_back({{7, 17, 0}, {18, 16, -1}, 1.8f, 0.5f, kCarrot, false});
    dot(7, 21, 0, 1.8f, kCoal);  // "Oh!"
    for (const float y : {28.0f, 34.0f, 40.0f}) dot(10.8f, y, 0, 1.2f, kCoal);
    for (const float side : {-1.0f, 1.0f}) {
      stick({0, 27, 9 * side}, {2, 0, 18 * side}, 1.2f, kStick);
      stick({2, 1, 18 * side}, {7, 0, 20 * side}, 0.8f, kStick);
      stick({0, 64, 6 * side}, {4, 74, 11 * side}, 2.4f, kHat);  // Boots.
      stick({4, 74, 11 * side}, {9, 74.5f, 12 * side}, 2.4f, kHat);
    }
    stick({12, 1, -31}, {12, 1.5f, -31}, 8, kHat);
    lumps.push_back({{12, 3, -31}, {13, 10, -30}, 5.5f, 6, kHat, false});
  } else {
    // Spec, sitting up, with his collar and a stick to fetch.
    lumps.push_back({{-6, 10, 0}, {-3, 14, 0}, 14, 12, kSnow});
    lumps.push_back({{0, 22, 0}, {4, 32, 0}, 9.5f, 7, kSnow});
    lumps.push_back({{5, 44, 0}, {7, 44, 0}, 8.5f, 8, kSnow});
    lumps.push_back({{12, 42, 0}, {20, 40.5f, 0}, 4.6f, 3.4f, kSnow});
    add_pair(lumps, {{8, 20, 5}, {10, 2, 5.5f}, 3.6f, 3.4f, kSnow});
    add_pair(lumps, {{-6, 6, 11}, {4, 3, 13}, 5.5f, 3.6f, kSnow});
    add_pair(lumps, {{3, 50, 7}, {0, 37, 11}, 2.4f, 4, {0.33f, 0.22f, 0.17f}, false});
    add_pair(lumps, {{13, 48, 4}, {13.1f, 48, 4}, 1.4f, 1.4f, kCoal, false});
    dot(23.3f, 41.5f, 0, 1.9f, kCoal);
    lumps.push_back({{3.2f, 33.5f, 0}, {4, 35, 0}, 8.3f, 8.2f, {0.07f, 0.20f, 0.88f}, false});
    stick({18, 36.5f, -15}, {18.5f, 37, 14}, 1.4f, kStick);
    lumps.push_back({{-18, 8, 0}, {-32, 17, 0}, 3, 1.6f, kSnow});
  }
  return sculpt(lumps, 0.9f, 3);
}

Mesh make_rabbit() {
  constexpr Vec3 kFur{0.50f, 0.41f, 0.32f};
  constexpr Vec3 kBelly{0.72f, 0.66f, 0.58f};
  std::vector<Lump> lumps{
      {{-7, 9.5f, 0}, {4, 10, 0}, 7.3f, 5.4f, kFur},
      {{-3, 5.5f, 0}, {5, 6.5f, 0}, 4.5f, 3.6f, kBelly},
      {{8, 14, 0}, {11, 15.6f, 0}, 4.2f, 4, kFur},
      {{13, 14.6f, 0}, {14.8f, 14.2f, 0}, 2.6f, 2.1f, kBelly},
      {{-14.5f, 10.5f, 0}, {-15.2f, 11.5f, 0}, 2.8f, 2.6f, {0.93f, 0.91f, 0.87f}},
      {{16.8f, 14.8f, 0}, {17, 14.8f, 0}, 0.7f, 0.7f, {0.45f, 0.24f, 0.22f}, false},
  };
  add_pair(lumps, {{9.3f, 18.5f, 1.6f}, {6, 29, 2.9f}, 1.35f, 1.5f, kFur, false});
  add_pair(lumps, {{-6, 7, 4.5f}, {-3, 5, 5}, 4.4f, 3, kFur});  // Haunches.
  add_pair(lumps, {{12.6f, 17, 3.1f}, {12.7f, 17, 3.2f}, 0.95f, 0.95f, kBlack, false});
  return sculpt(lumps, 0.85f, 2.5f);
}

Mesh make_squirrel() {
  constexpr Vec3 kFur{0.58f, 0.27f, 0.11f};
  constexpr Vec3 kTail{0.66f, 0.33f, 0.14f};
  constexpr Vec3 kBelly{0.86f, 0.77f, 0.64f};
  std::vector<Lump> lumps{
      {{-5, 7, 0}, {4, 9, 0}, 5, 4, kFur},
      {{-1, 5, 0}, {5, 7, 0}, 3.6f, 3, kBelly},
      {{8, 13, 0}, {10.5f, 13.6f, 0}, 3.4f, 3, kFur},
      {{12.4f, 12.9f, 0}, {13.6f, 12.6f, 0}, 1.8f, 1.4f, kBelly},
      {{15, 13, 0}, {15.1f, 13, 0}, 0.6f, 0.6f, kBlack, false},
      {{-9, 7, 0}, {-15, 12, 0}, 2.2f, 3.8f, kTail},
      {{-15, 12, 0}, {-15.5f, 22, 0}, 3.8f, 4.6f, kTail},
      {{-15.5f, 22, 0}, {-19.5f, 28, 0}, 4.6f, 2.4f, kTail},
  };
  add_pair(lumps, {{8, 16.3f, 2}, {7.6f, 18.8f, 2.4f}, 1, 0.6f, kFur});
  add_pair(lumps, {{11, 14.6f, 2.4f}, {11.1f, 14.6f, 2.5f}, 0.8f, 0.8f, kBlack, false});
  return sculpt(lumps, 0.8f, 2);
}

Mesh make_critter_leg(Vec3 color) {
  const std::array<Lump, 2> lumps{{{{0, 0, 0}, {0.5f, -4.5f, 0}, 1.8f, 1.2f, color},
                                   {{0.5f, -5, 0}, {3, -5.2f, 0}, 1.2f, 1, color}}};
  return sculpt(lumps, 0.6f, 1);
}

Mesh make_bread_bag() {
  constexpr Vec3 kPlastic{0.80f, 0.86f, 0.90f};
  constexpr Vec3 kBread{0.72f, 0.47f, 0.22f};
  const std::array<Lump, 6> lumps{
      {{{-11, 7.5f, -3}, {9, 7.5f, -3}, 6, 6, kPlastic},  // Two rows of slices.
       {{-11, 7.5f, 3}, {9, 7.5f, 3}, 6, 6, kPlastic},
       {{-9, 10, 0}, {7, 10, 0}, 5.4f, 5.4f, kPlastic},
       {{12, 7.5f, 0}, {17, 6.5f, 0}, 4.6f, 1.5f, kPlastic},  // Twisted shut.
       {{17, 6.5f, 0}, {18, 6.5f, 0}, 1.7f, 1.7f, {0.85f, 0.15f, 0.12f}, false},
       {{18.5f, 6.5f, 0}, {23, 7.5f, 0}, 1.4f, 3.6f, kPlastic}}};
  Mesh mesh = sculpt(lumps, 0.8f, 2);
  for (engine::MeshVertex& v : mesh.vertices) {
    // A clear window that shows the slices, between two printed bands.
    const float x = v.position.x + 1;
    if (std::abs(x) < 7) {
      const float slice = 0.5f + 0.5f * std::sin(x * 2.6f);
      v.color = mix(kBread, {0.90f, 0.76f, 0.52f}, slice * 0.7f);
    } else if (std::abs(x) < 10) {
      v.color = {0.13f, 0.27f, 0.62f};
    }
    // Creases.
    const float crease = smooth_noise(v.position.x / 2.2f + v.position.z,
                                      v.position.y / 2.2f - v.position.z, 41);
    v.normal.x += (crease - 0.5f) * 0.9f;
    v.normal.z += (crease - 0.5f) * 0.7f;
  }
  return mesh;
}

Mesh make_wrapping_paper() {
  constexpr int kSteps = 26;
  constexpr float kSize = 34;
  // A sheet that has been crumpled and opened again, with one corner curling up.
  const auto surface = [](float u, float v) -> Vec3 {
    const float curl = std::max(u + v - 1.15f, 0.0f);
    const float folds = std::abs(smooth_noise(u * 5, v * 5, 51) - 0.5f) * 11 +
                        std::abs(smooth_noise(u * 11, v * 11, 52) - 0.5f) * 5;
    return {(u - 0.5f) * kSize - curl * 14, 3 + folds + curl * curl * 40,
            (v - 0.5f) * kSize * 0.75f - curl * 10};
  };
  Mesh mesh;
  for (int j = 0; j <= kSteps; ++j) {
    for (int i = 0; i <= kSteps; ++i) {
      const float u = static_cast<float>(i) / kSteps;
      const float v = static_cast<float>(j) / kSteps;
      const Vec3 at = surface(u, v);
      const Vec3 du = surface(u + 0.01f, v);
      const Vec3 dv = surface(u, v + 0.01f);
      const Vec3 a{du.x - at.x, du.y - at.y, du.z - at.z};
      const Vec3 b{dv.x - at.x, dv.y - at.y, dv.z - at.z};
      Vec3 normal{b.y * a.z - b.z * a.y, b.z * a.x - b.x * a.z,
                  b.x * a.y - b.y * a.x};
      const float length =
          std::max(std::hypot(normal.x, normal.y, normal.z), 1e-6f);
      normal = {normal.x / length, normal.y / length, normal.z / length};

      const float stripe = std::fmod((u + v) * 5, 1.0f);
      Vec3 color{0.74f, 0.07f, 0.09f};
      if (stripe < 0.22f) color = {0.93f, 0.90f, 0.84f};
      if (stripe > 0.55f && stripe < 0.72f) color = {0.10f, 0.40f, 0.18f};
      mesh.vertices.push_back({at, normal, color});
    }
  }
  for (std::uint32_t j = 0; j < kSteps; ++j) {
    for (std::uint32_t i = 0; i < kSteps; ++i) {
      const std::uint32_t a = j * (kSteps + 1) + i;
      const std::uint32_t b = a + kSteps + 1;
      for (const auto v : {a, a + 1, b, a + 1, b + 1, b}) mesh.indices.push_back(v);
    }
  }
  return mesh;
}

Mesh make_sparkle() {
  const std::array<Lump, 1> ball{{{{0, 0, 0}, {0, 0, 0}, 1, 1, {1, 0.85f, 0.45f}}}};
  return sculpt(ball, 0.5f, 0.1f);
}

namespace {

// Fewer leaves, so each has to be larger to cover as much.
Mesh make_tree(int variant, float trunk_detail, int leaves, float core_detail,
               float leaf_size) {
  const auto random = [variant](int salt) { return random_at(variant, 7, salt); };
  constexpr Vec3 kBark{0.33f, 0.25f, 0.18f};
  const float lean = (random(1) - 0.5f) * 8;
  std::vector<Lump> trunk{{{0, -4, 0}, {lean * 0.4f, 24, 0}, 5.2f, 3.6f, kBark},
                          {{lean * 0.4f, 24, 0}, {lean, 58, 0}, 3.6f, 1.8f, kBark}};
  std::vector<Crown> crowns{{{lean, 72, 0}, 20}};
  for (int i = 0; i < 6; ++i) {
    const float angle = (static_cast<float>(i) + random(10 + i) * 0.7f) * 1.047f;
    const float out = 14 + 5 * random(20 + i);
    const Vec3 center{lean + std::cos(angle) * out, 54 + 14 * random(30 + i),
                      std::sin(angle) * out};
    crowns.push_back({center, 13 + 4 * random(40 + i)});
    trunk.push_back({{lean * 0.5f, 34, 0}, center, 1.8f, 0.9f, kBark});  // Branch.
  }
  // Roots.
  for (int i = 0; i < 4; ++i) {
    const float angle = (static_cast<float>(i) + random(50 + i)) * 1.57f;
    trunk.push_back({{0, 3, 0},
                     {std::cos(angle) * 9, -2, std::sin(angle) * 9},
                     3, 1.2f, kBark});
  }
  Mesh mesh = sculpt(trunk, trunk_detail, 3);
  add_foliage(mesh, crowns, {lean, 58, 0}, leaves, variant, core_detail, leaf_size);
  return mesh;
}

}  // namespace

Mesh make_tree(int variant) { return make_tree(variant, 1.8f, 260, 4, 1); }
Mesh make_far_tree(int variant) { return make_tree(variant, 3.4f, 75, 7, 1.75f); }

Mesh make_bush(int variant) {
  const auto random = [variant](int salt) { return random_at(variant, 9, salt); };
  std::vector<Crown> crowns{{{0, 9, 0}, 14}};
  for (int i = 0; i < 4; ++i) {
    const float angle = (static_cast<float>(i) + random(10 + i)) * 1.57f;
    crowns.push_back({{std::cos(angle) * 13, 6 + 3 * random(20 + i),
                       std::sin(angle) * 9},
                      9 + 3 * random(30 + i)});
  }
  Mesh mesh;
  add_foliage(mesh, crowns, {0, 0, 0}, 170, variant + 100);
  return mesh;
}

}  // namespace game
