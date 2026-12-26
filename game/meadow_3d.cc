#include "game/meadow_3d.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/map.h"
#include "game/meadow.h"
#include "game/models.h"
#include "game/noise.h"
#include "game/terrain.h"

namespace game {
namespace {

using engine::Mat4;
using engine::rotation_x;
using engine::rotation_y;
using engine::rotation_z;
using engine::scaling;
using engine::translation;
using engine::Vec2;
using engine::Vec3;

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

float smoothstep(float low, float high, float x) {
  const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}

// A screen color as an amount of light. See to_linear in scene3d.metal.
Vec3 to_light(engine::Color color) {
  const auto channel = [](std::uint8_t c) {
    return std::pow(static_cast<float>(c) / 255, 2.2f);
  };
  return {channel(color.r), channel(color.g), channel(color.b)};
}

// The sun crosses the sky from left to right, taking the shadows with it. After
// sunset the moon takes over. Both are dark at the moment they swap.
void light_the_sky(engine::View3D& view, float time_of_day) {
  // Days since noon, so negative in the morning.
  const float since_noon = time_of_day < 0.5f ? time_of_day : time_of_day - 1;
  const float from_noon = std::abs(since_noon);
  const Vec3 day = to_light(Meadow::daylight(time_of_day));

  const bool sun_is_up = from_noon < 0.34f;
  const float angle = since_noon / 0.34f * 1.32f;
  Vec3 to_sun = sun_is_up ? Vec3{std::sin(angle) + 0.25f, std::cos(angle), -0.5f}
                          : Vec3{-0.45f, 0.8f, -0.4f};
  to_sun = to_sun * (1 / std::hypot(to_sun.x, to_sun.y, to_sun.z));
  view.to_sun = to_sun;
  constexpr Vec3 kSunColor{3.6f, 3.3f, 2.8f};
  constexpr Vec3 kMoonColor{0.10f, 0.15f, 0.27f};
  view.sun = sun_is_up
                 ? day * kSunColor * smoothstep(0.34f, 0.27f, from_noon)
                 : kMoonColor * smoothstep(0.35f, 0.42f, from_noon);

  view.sky = day * Vec3{0.62f, 0.78f, 1.0f} + Vec3{0.022f, 0.034f, 0.065f};
  view.bounce = view.sky * Vec3{0.42f, 0.42f, 0.26f};
  view.horizon = day * Vec3{0.62f, 0.72f, 0.80f} + Vec3{0.010f, 0.016f, 0.030f};
}

// Cuts a landscape into square blocks. The engine skips meshes that are out of view,
// which can't work for one that spans the whole world.
std::vector<engine::Mesh> split(const engine::Mesh& whole) {
  constexpr float kBlock = 240;
  struct Block {
    engine::Mesh mesh;
    std::unordered_map<std::uint32_t, std::uint32_t> new_index;
  };
  std::map<std::pair<int, int>, Block> blocks;
  for (std::size_t i = 0; i + 2 < whole.indices.size(); i += 3) {
    const Vec3 at = whole.vertices[whole.indices[i]].position;
    Block& block = blocks[{static_cast<int>(std::floor(at.x / kBlock)),
                           static_cast<int>(std::floor(at.z / kBlock))}];
    for (std::size_t j = i; j < i + 3; ++j) {
      const std::uint32_t old_index = whole.indices[j];
      const auto [it, is_new] = block.new_index.try_emplace(
          old_index, static_cast<std::uint32_t>(block.mesh.vertices.size()));
      if (is_new) block.mesh.vertices.push_back(whole.vertices[old_index]);
      block.mesh.indices.push_back(it->second);
    }
  }
  std::vector<engine::Mesh> meshes;
  for (auto& [place, block] : blocks) meshes.push_back(std::move(block.mesh));
  return meshes;
}

}  // namespace

void Meadow3D::load(engine::Renderer& renderer) {
  constexpr engine::Material kFur{.grain = 0.16f, .grain_size = 0.9f, .shine = 0.06f};
  dog_ = renderer.load_mesh(make_dog(), kFur);
  front_leg_ = renderer.load_mesh(make_dog_front_leg(), kFur);
  hind_leg_ = renderer.load_mesh(make_dog_hind_leg(), kFur);
  constexpr engine::Material kFluff{.grain = 0.3f, .grain_size = 0.8f};
  rabbit_ = renderer.load_mesh(make_rabbit(), kFluff);
  rabbit_leg_ = renderer.load_mesh(make_critter_leg({0.50f, 0.41f, 0.32f}), kFluff);
  squirrel_ = renderer.load_mesh(make_squirrel(), kFluff);
  squirrel_leg_ =
      renderer.load_mesh(make_critter_leg({0.58f, 0.27f, 0.11f}), kFluff);
  bread_bag_ = renderer.load_mesh(make_bread_bag(), {.shine = 0.5f});
  wrapping_paper_ = renderer.load_mesh(make_wrapping_paper(),
                                       {.shine = 0.25f, .two_sided = true});
  sparkle_ = renderer.load_mesh(make_sparkle(), {.glow = 4, .casts_shadow = false});

  constexpr engine::Material kLeaves{
      .grain = 0.2f, .grain_size = 2, .catches_snow = true};
  PlantMeshes plants;
  int variant = 0;
  for (auto& tree : plants.trees) tree = renderer.load_mesh(make_tree(variant++), kLeaves);
  for (std::size_t i = 0; i < plants.far_trees.size(); ++i) {
    plants.far_trees[i] = renderer.load_mesh(make_far_tree(static_cast<int>(i)), kLeaves);
  }
  for (auto& bush : plants.bushes) {
    bush = renderer.load_mesh(make_bush(variant++), kLeaves);
  }

  for (std::size_t i = 0; i < plants.snowmen.size(); ++i) {
    plants.snowmen[i] = renderer.load_mesh(make_snowman(static_cast<int>(i)),
                                           {.grain = 0.06f, .grain_size = 1.2f});
  }

  // Working out the landscapes takes far longer than sending them to the GPU. So do
  // the first part for all tracks at once, each on its own thread.
  struct Meshes {
    std::vector<engine::Mesh> ground;
    std::vector<engine::Mesh> grass;
    engine::Mesh water;
    engine::Mesh flowers;
  };
  std::vector<std::future<Meshes>> pending;
  for (const Map& map : kTracks) {
    pending.push_back(std::async(std::launch::async, [&map]() -> Meshes {
      return {.ground = split(make_ground(map)),
              .grass = split(make_grass(map)),
              .water = make_water(map),
              .flowers = make_flowers(map)};
    }));
  }
  landscapes_.clear();
  for (std::size_t i = 0; i < kTracks.size(); ++i) {
    const Meshes meshes = pending[i].get();
    Landscape& landscape = landscapes_.emplace_back();
    for (const engine::Mesh& block : meshes.ground) {
      landscape.ground.push_back(
          renderer.load_mesh(block, {.grain = 0.35f, .grain_size = 3.5f, .catches_snow = true}));
    }
    // Shadows of single blades would be finer than the shadow map's pixels.
    for (const engine::Mesh& block : meshes.grass) {
      landscape.grass.push_back(renderer.load_mesh(block, {.casts_shadow = false}));
    }
    landscape.water = renderer.load_mesh(
        meshes.water, {.surface = engine::Surface::kWater, .casts_shadow = false});
    landscape.flowers = renderer.load_mesh(meshes.flowers, {.casts_shadow = false});
    landscape.plants = grow_plants(kTracks[i], plants);
  }
}

std::vector<Meadow3D::Plant> Meadow3D::grow_plants(const Map& map,
                                                   const PlantMeshes& meshes) {
  std::vector<Plant> plants;
  const auto plant = [&](engine::MeshId mesh, float x, float y, float size,
                         int column, int row) {
    const float shade = 0.85f + 0.3f * random_at(column, row, 63);
    plants.push_back(
        {.mesh = mesh,
         .place = translation(x, ground_height(map, x, y), -y) *
                  rotation_y(random_at(column, row, 61) * 6.2832f) * scaling(size),
         .tint = {shade * (0.9f + 0.25f * random_at(column, row, 64)), shade,
                  shade * 0.95f}});
  };
  // The trees on the map, and a forest around it.
  for (int row = -13; row <= map.rows(); ++row) {
    for (int column = -13; column < map.columns() + 13; ++column) {
      const bool on_map =
          column >= 0 && column < map.columns() && row >= 0 && row < map.rows();
      if (on_map ? map.at(column, row) != 'T' : random_at(column, row, 65) > 0.6f) {
        continue;
      }
      // Those the player can bump into stay in the middle of their tile.
      const bool inside =
          column > 0 && column < map.columns() - 1 && row > 0 && row < map.rows() - 1;
      const float shift = inside ? 0 : 26;
      const float x = (static_cast<float>(column) + 0.5f) * kTile +
                      (random_at(column, row, 66) - 0.5f) * shift;
      const float y = (static_cast<float>(row) + 0.5f) * kTile +
                      (random_at(column, row, 67) - 0.5f) * shift;
      const auto pick = static_cast<std::size_t>(random_at(column, row, 68) * 64);
      // Along the near edge, trees would hide the dog. Grow bushes there.
      if (row >= map.rows() - 1) {
        plant(meshes.bushes[pick % meshes.bushes.size()], x, y,
              0.9f + 0.4f * random_at(column, row, 62), column, row);
      } else {
        const float size = 0.8f + 0.35f * random_at(column, row, 62);
        // Nobody gets close to those beyond the edge of the map.
        const auto& kinds = on_map ? meshes.trees : meshes.far_trees;
        plant(kinds[pick % kinds.size()], x, y, inside ? 0.85f : size, column, row);
      }
    }
  }

  const std::vector<Spot> spots = snowman_spots(map);
  for (std::size_t i = 0; i < spots.size(); ++i) {
    const float x = (static_cast<float>(spots[i].column) + 0.5f) * kTile;
    const float y = (static_cast<float>(spots[i].row) + 0.5f) * kTile;
    // The tree that is there in summer.
    for (Plant& plant : plants) {
      const engine::Vec4& at = plant.place.columns[3];
      if (std::hypot(at.x - x, at.z + y) < 1) plant.in_winter = false;
    }
    // Facing the viewer, more or less.
    const float turn = 1.57f + (i % 2 == 0 ? -0.5f : 0.4f);
    plants.push_back({.mesh = meshes.snowmen[i % meshes.snowmen.size()],
                      .place = translation(x, ground_height(map, x, y) - 1, -y) *
                               rotation_y(turn),
                      .tint = {1, 1, 1},
                      .in_summer = false});
  }
  return plants;
}

void Meadow3D::draw_dog(engine::Renderer& renderer, const Entity& dog,
                        const Mat4& place) const {
  const float pace = dog.speed * std::hypot(dog.direction.x, dog.direction.y) / 240;
  const float moving = std::min(dog.walked / 30, 1.0f);
  // Nudge the touch stick and it trots; push it further and it breaks into a run.
  const float gallop = smoothstep(0.45f, 0.85f, pace) * moving;
  const float stride = dog.walked / 112 * 6.2832f;
  const float swing = std::sin(stride);

  // A pointer runs like a race dog: the back stays level and the legs do the work.
  // They fling far apart, then cross underneath. The body only lengthens a little
  // with them, and runs slightly lower than it stands.
  const float height = -1.2f * gallop;
  const float rock = 0.02f * std::cos(stride) * moving;
  const float stretch = 1 + 0.05f * swing * gallop;
  const Mat4 body = place * translation(0, height, 0) * rotation_z(rock);
  const auto lengthen = [](engine::Vec4& axis, float amount) {
    axis = {axis.x * amount, axis.y * amount, axis.z * amount, axis.w * amount};
  };
  Mat4 stretched = body;
  lengthen(stretched.columns[0], stretch);
  renderer.draw_mesh(dog_, stretched);

  // A trot moves opposite corners together. A gallop moves the front pair together
  // and the hind pair the other way, each with one leg slightly ahead.
  const auto leg = [&](engine::MeshId mesh, float x, float side, float trot_phase,
                       float gallop_phase) {
    const float phase = std::lerp(trot_phase, gallop_phase, gallop);
    const float reach = std::sin(stride + phase) * moving;
    Mat4 at = body * translation(x * stretch, 15.5f, side) *
              rotation_z(reach * (0.6f + 0.65f * gallop));
    // The joints straighten at both ends of the swing, so the leg gets longer.
    lengthen(at.columns[1], 1 + 0.22f * reach * reach * gallop);
    renderer.draw_mesh(mesh, at);
  };
  leg(front_leg_, 8, 4, 0, 0.2f);
  leg(front_leg_, 8, -4, 3.1f, -0.25f);
  leg(hind_leg_, -14, 4, 3.4f, 2.95f);
  leg(hind_leg_, -14, -4, 0.3f, 3.35f);
}

void Meadow3D::draw_critter(engine::Renderer& renderer, const Entity& critter,
                            const Mat4& place) const {
  const bool rabbit = critter.kind == Kind::kRabbit;
  // Both move in hops: up and forward, nose down on landing.
  const float hop = critter.walked / (rabbit ? 44 : 30) * 3.1416f;
  const float height = std::abs(std::sin(hop)) * (critter.speed > 100 ? 9 : 4);
  const bool moving = critter.walked > 0;
  const Mat4 body = place * translation(0, moving ? height : 0, 0) *
                    rotation_z(moving ? std::cos(hop) * std::sin(hop) * 0.35f : 0);
  renderer.draw_mesh(rabbit ? rabbit_ : squirrel_, body);
  const float swing = moving ? std::sin(hop * 2) * 0.8f : 0;
  const engine::MeshId leg = rabbit ? rabbit_leg_ : squirrel_leg_;
  for (const float side : {-3.0f, 3.0f}) {
    renderer.draw_mesh(leg, body * translation(5, 6, side) * rotation_z(swing));
    renderer.draw_mesh(leg, body * translation(-6, 6, side * 1.4f) *
                                rotation_z(-swing) * scaling(1.1f));
  }
}

void Meadow3D::render(engine::Renderer& renderer, std::size_t track,
                      const std::vector<Entity>& entities, float time_of_day,
                      bool winter, float alpha) const {
  const Map& map = kTracks[track];
  const Landscape& landscape = landscapes_[track];
  // Where an entity touches the ground: the middle of its feet.
  const auto feet = [alpha](const Entity& e) -> Vec2 {
    return {std::lerp(e.previous.x, e.position.x, alpha) + kTile / 2,
            std::lerp(e.previous.y, e.position.y, alpha) + 38};
  };
  const Entity& dog = entities.front();
  const Vec2 at_dog = feet(dog);

  // Follow the dog, but stop before too much of the outside comes into view. A
  // wider screen shows more, so it stops sooner.
  const float wider = renderer.view().x / Meadow::kViewWidth;
  const float margin = 330 * wider;
  const Vec2 center{std::clamp(at_dog.x, margin, map.size().x - margin),
                    std::clamp(at_dog.y, 210.0f, map.size().y - 170)};
  // A squarer screen sees further up and down, rather than less to the sides.
  const float taller = renderer.view().y / Meadow::kViewHeight;
  const float vertical_angle =
      taller > 1 ? 2 * std::atan(std::tan(0.4f) * taller) : 0.8f;
  engine::View3D view{.target = {center.x, 10, -center.y},
                      .distance = 500,
                      .tilt = 0.72f,
                      .vertical_angle = vertical_angle,
                      .haze = 0.0002f,
                      .seconds = dog.age};
  light_the_sky(view, time_of_day);
  if (winter) {
    view.snow = 1;
    // Weaker, whiter sun, and the bright ground lights everything from below.
    view.sun = view.sun * Vec3{0.62f, 0.68f, 0.80f};
    view.bounce = view.sky * 0.6f;
  }
  renderer.begin_3d(view);

  for (const auto block : landscape.ground) renderer.draw_mesh(block, scaling(1));
  if (!winter) {  // Otherwise they are under the snow.
    for (const auto block : landscape.grass) renderer.draw_mesh(block, scaling(1));
    renderer.draw_mesh(landscape.flowers, scaling(1));
  }
  renderer.draw_mesh(landscape.water, scaling(1));
  for (const Plant& plant : landscape.plants) {
    if (winter ? plant.in_winter : plant.in_summer) {
      renderer.draw_mesh(plant.mesh, plant.place, plant.tint);
    }
  }

  for (const Entity& entity : entities) {
    if (entity.up_tree_for > 0) continue;
    const Vec2 at = feet(entity);
    const Mat4 place = translation(at.x, ground_height(map, at.x, at.y), -at.y) *
                       rotation_y(entity.heading);
    switch (entity.kind) {
      case Kind::kDog: draw_dog(renderer, entity, place); break;
      case Kind::kRabbit:
      case Kind::kSquirrel: draw_critter(renderer, entity, place); break;
      case Kind::kBreadBag: {
        // Shuffles along, rocking, in small hops.
        const float shuffle = std::sin(entity.walked / 9);
        renderer.draw_mesh(bread_bag_, place *
                                           translation(0, std::abs(shuffle) * 4, 0) *
                                           rotation_z(shuffle * 0.18f) * scaling(1.1f));
        break;
      }
      case Kind::kWrappingPaper: {
        // Tumbles as the wind drags it along.
        const float roll = std::sin(entity.walked / 14);
        renderer.draw_mesh(wrapping_paper_,
                           place * translation(0, std::abs(roll) * 5, 0) *
                               rotation_z(roll * 0.4f) * rotation_x(roll * 0.3f));
        break;
      }
      case Kind::kSparkle: {
        // A ring of sparks flying apart, brief enough not to need physics.
        for (int i = 0; i < 9; ++i) {
          const float angle = static_cast<float>(i) * 0.698f;
          const float out = 8 + 60 * entity.age;
          renderer.draw_mesh(
              sparkle_, translation(at.x + std::cos(angle) * out,
                                    18 + 30 * entity.age + 8 * std::sin(angle * 3),
                                    -at.y + std::sin(angle) * out) *
                            scaling(2.2f * (1 - entity.age / 0.42f) + 0.1f));
        }
        renderer.add_lamp({at.x, 25, -at.y}, 130, Vec3{2, 1.6f, 0.8f});
        break;
      }
    }
  }
  // The lantern on its collar. By day it makes no visible difference.
  const float flicker = 1 + 0.05f * std::sin(dog.age * 11) +
                        0.05f * std::sin(dog.age * 17.3f);
  renderer.add_lamp({at_dog.x + 24 * std::cos(dog.heading), 34,
                     -at_dog.y - 24 * std::sin(dog.heading)},
                    270, Vec3{1.5f, 0.95f, 0.45f} * flicker);
}

}  // namespace game
