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

constexpr Vec3 kLiver{0.33f, 0.19f, 0.13f};
constexpr Vec3 kDarkLiver{0.24f, 0.13f, 0.09f};
constexpr Vec3 kWhite{0.80f, 0.76f, 0.70f};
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

// A pointer's white coat is covered in small liver-colored flecks.
void add_flecks(Mesh& mesh) {
  for (engine::MeshVertex& v : mesh.vertices) {
    if (v.color.x < 0.6f) continue;
    const float fleck =
        smooth_noise(v.position.x / 1.3f + v.position.z * 0.7f,
                     v.position.y / 1.3f + v.position.z * 0.5f, 31);
    const float patch = smooth_noise(v.position.x / 9 + 3, v.position.y / 9, 32);
    const float amount =
        std::clamp((fleck - 0.62f + 0.3f * (patch - 0.5f)) * 5, 0.0f, 0.85f);
    v.color = mix(v.color, kLiver, amount);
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

Mesh make_dog() {
  std::vector<Lump> lumps{
      {{9, 21, 0}, {2, 21.5f, 0}, 7.2f, 7, kWhite},              // Chest.
      {{2, 22, 0}, {-11, 23.5f, 0}, 6.4f, 5, kWhite},            // Belly.
      {{-5, 25, 0}, {-9, 25, 0}, 4.6f, 4.6f, kLiver},            // Saddle.
      {{-12, 23.5f, 0}, {-16, 22.5f, 0}, 5.6f, 5, kLiver},       // Rump.
      {{11, 24.5f, 0}, {17.5f, 32, 0}, 5, 3.7f, kLiver},         // Neck.
      {{19, 35.5f, 0}, {22, 35.6f, 0}, 4.5f, 3.9f, kLiver},      // Head.
      {{24, 34.6f, 0}, {30, 33.4f, 0}, 2.7f, 2, kLiver},         // Muzzle.
      {{-18, 25, 0}, {-26, 30, 0}, 1.5f, 0.9f, kLiver},          // Docked tail.
      {{13.8f, 27.7f, 0}, {15, 29.1f, 0}, 5, 4.7f, {0.95f, 0.42f, 0.08f}, false},
      {{31.6f, 34.2f, 0}, {31.9f, 34.1f, 0}, 1.25f, 1.1f, kBlack, false},
  };
  add_pair(lumps, {{-14, 21, 3.6f}, {-15, 15, 4}, 4.6f, 3, kWhite});   // Thigh.
  add_pair(lumps, {{8, 20, 4}, {8, 15, 4}, 3.9f, 2.6f, kWhite});       // Shoulder.
  add_pair(lumps, {{18.3f, 37.6f, 3.9f}, {17.6f, 30.5f, 5.6f}, 1.3f, 2.2f,
                   kDarkLiver, false});                                // Ear.
  add_pair(lumps, {{23.6f, 37, 2.9f}, {23.7f, 37, 3}, 0.85f, 0.85f, kBlack, false});
  Mesh mesh = sculpt(lumps, 0.8f, 3);
  add_flecks(mesh);
  return mesh;
}

Mesh make_dog_front_leg() {
  const std::array<Lump, 3> lumps{
      {{{0, 0, 0}, {0.3f, -7, 0}, 2.4f, 1.7f, kWhite},
       {{0.3f, -7, 0}, {0, -13.5f, 0}, 1.7f, 1.35f, kWhite},
       {{0.3f, -14.2f, 0}, {2.2f, -14.3f, 0}, 1.5f, 1.4f, kWhite}}};
  Mesh mesh = sculpt(lumps, 0.7f, 1.5f);
  add_flecks(mesh);
  return mesh;
}

Mesh make_dog_hind_leg() {
  // The hock points backwards, which is what makes it look like a dog.
  const std::array<Lump, 3> lumps{
      {{{0, 0, 0}, {-3.6f, -7, 0}, 2.8f, 1.8f, kWhite},
       {{-3.6f, -7, 0}, {-2.2f, -13.5f, 0}, 1.7f, 1.35f, kWhite},
       {{-1.9f, -14.2f, 0}, {0, -14.3f, 0}, 1.5f, 1.4f, kWhite}}};
  Mesh mesh = sculpt(lumps, 0.7f, 1.5f);
  add_flecks(mesh);
  return mesh;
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
