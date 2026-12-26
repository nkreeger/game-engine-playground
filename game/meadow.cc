#include "game/meadow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "engine/camera.h"
#include "game/map.h"
#include "game/movement.h"
#include "game/noise.h"

namespace game {
namespace {

using engine::Rect;
using engine::Vec2;

static_assert(kTile == Meadow::kTileSize);
// All in units per second. The dog is faster than everything it chases.
constexpr float kDogSpeed = 240;
constexpr float kCritterWalkSpeed = 50;
constexpr float kRabbitRunSpeed = 190;
constexpr float kSquirrelRunSpeed = 150;  // Slow, but it only needs a tree.
// These are averages: see start_track(). Paper is quick but blows about in gusts. Bags
// are slow, and never let up.
constexpr float kBagSpeed = 65;
constexpr float kPaperSpeed = 105;

constexpr float kFearDistance = 120;
constexpr float kClimbDistance = 48;  // From a squirrel's feet to a tree.
constexpr float kTreeSeconds = 4;     // How long a squirrel stays up there.
constexpr float kSafeSeconds = 2;
constexpr float kStrideLength = 28;  // Units walked per animation frame.
constexpr float kFastForward = 10;  // How much Space speeds up the sun.

// Where each sprite sits in assets/sprites.png, a grid of 16x16 images.
constexpr Rect sheet_cell(int column, int row) {
  return {.x = column * 16.0f, .y = row * 16.0f, .w = 16, .h = 16};
}
constexpr Rect kSnowman = sheet_cell(0, 6);

// The second-last row has the same tiles as the first, but in winter.
Rect tile_sprite(char tile, bool winter) {
  const int row = winter ? 5 : 0;
  switch (tile) {
    case '*': return sheet_cell(1, row);
    case ':': return sheet_cell(2, row);
    case '~': return sheet_cell(3, row);
    case 'T': return sheet_cell(4, row);
    default: return sheet_cell(0, row);
  }
}

Entity make_entity(Kind kind, Vec2 position) {
  return {.kind = kind, .position = position, .previous = position};
}

struct Glow {
  float radius = 0;  // 0: gives off no light.
  engine::Color color;
};

// Lights stay on all day. In daylight they make no visible difference, just like
// real ones, so nothing needs to switch them on at dusk.
Glow entity_glow(const Entity& entity) {
  switch (entity.kind) {
    case Kind::kDog: {
      // A lantern on its collar. Two waves of unrelated speeds make an uneven
      // flicker.
      const float flicker =
          std::sin(entity.age * 11) + std::sin(entity.age * 17.3f);
      return {.radius = 230 + 4 * flicker, .color = {255, 190, 110}};
    }
    case Kind::kSparkle: return {.radius = 130, .color = {255, 235, 150}};
    case Kind::kRabbit:
    case Kind::kSquirrel:
    case Kind::kBreadBag:
    case Kind::kWrappingPaper: return {};
  }
  return {};
}

// Moves a walker, stopping at trees and water. Returns false if it was stopped.
bool walk(const Map& map, Entity& walker, float dt) {
  if (walker.direction.x != 0) walker.facing_left = walker.direction.x < 0;
  if (walker.direction.x != 0 || walker.direction.y != 0) {
    // Turn towards the new direction, the short way around, over a few updates.
    constexpr float kPi = 3.14159265f;
    const float wanted = std::atan2(walker.direction.y, walker.direction.x);
    const float turn = std::remainder(wanted - walker.heading, 2 * kPi);
    walker.heading += turn * std::min(12 * dt, 1.0f);
  }

  // Try each axis separately. Walking diagonally into a wall then still slides
  // along it, where a single combined test would stop dead.
  const Vec2 from = walker.position;
  const float distance = walker.speed * dt;
  const Vec2 moved_x{from.x + walker.direction.x * distance, from.y};
  const bool x_ok = !is_blocked(map, moved_x);
  if (x_ok) walker.position = moved_x;
  const Vec2 moved_y{walker.position.x, from.y + walker.direction.y * distance};
  const bool y_ok = !is_blocked(map, moved_y);
  if (y_ok) walker.position = moved_y;

  const float step =
      std::hypot(walker.position.x - from.x, walker.position.y - from.y);
  walker.walked = step > 0 ? walker.walked + step : 0;
  return x_ok && y_ok;
}

// The point where an entity touches the ground.
Vec2 feet_of(const Entity& entity) {
  return {entity.position.x + kTile / 2, entity.position.y + 38};
}

bool is_critter(Kind kind) {
  return kind == Kind::kRabbit || kind == Kind::kSquirrel;
}

// Tiles are numbered row by row. An entity is on the one its feet are on.
int tile_of(const Map& map, Vec2 position) {
  const Vec2 at{position.x + kTile / 2, position.y + 38};
  return static_cast<int>(at.y / kTile) * map.columns() +
         static_cast<int>(at.x / kTile);
}

// Whether a walker could go from one position to the other in a straight line.
bool is_clear(const Map& map, Vec2 from, Vec2 to) {
  const int steps = static_cast<int>(std::hypot(to.x - from.x, to.y - from.y) / 12);
  for (int i = 1; i <= steps; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(steps);
    if (is_blocked(map, 
            {std::lerp(from.x, to.x, t), std::lerp(from.y, to.y, t)})) {
      return false;
    }
  }
  return true;
}

struct Tree {
  Vec2 direction;  // From the given point, with length 1.
  float distance = 0;
};

// The nearest tree that isn't towards the danger. `away` points away from it.
Tree nearest_safe_tree(const Map& map, Vec2 from, Vec2 away) {
  Tree nearest{.direction = {}, .distance = 1e9f};
  for (int row = 0; row < map.rows(); ++row) {
    for (int column = 0; column < map.columns(); ++column) {
      if (map.at(column, row) != 'T') continue;
      const Rect tile = tile_rect(column, row);
      const Vec2 to{tile.x + kTile / 2 - from.x, tile.y + kTile / 2 - from.y};
      const float distance = std::hypot(to.x, to.y);
      const bool safe = to.x * away.x + to.y * away.y > 0;
      if (safe && distance < nearest.distance) {
        nearest = {.direction = {to.x / distance, to.y / distance},
                   .distance = distance};
      }
    }
  }
  return nearest;
}

Rect entity_sprite(const Entity& entity) {
  const int step = static_cast<int>(entity.walked / kStrideLength) % 2;
  switch (entity.kind) {
    case Kind::kDog: return sheet_cell(step, 3);
    case Kind::kRabbit: return sheet_cell(step, 4);
    case Kind::kSquirrel: return sheet_cell(2 + step, 4);
    case Kind::kBreadBag: return sheet_cell(2, 3);
    case Kind::kWrappingPaper: return sheet_cell(3, 3);
    case Kind::kSparkle: return sheet_cell(4, 2);
  }
  return {};
}

}  // namespace

engine::Color Meadow::daylight(float time_of_day) {
  struct Moment {
    float time;
    engine::Color color;
  };
  constexpr engine::Color kDay{255, 255, 255};
  constexpr engine::Color kNight{38, 48, 98};  // Blue, not black: moonlight.
  constexpr std::array<Moment, 8> kMoments{{{0.00f, kDay},
                                            {0.20f, kDay},
                                            {0.28f, {255, 165, 110}},  // Sunset.
                                            {0.36f, kNight},
                                            {0.70f, kNight},
                                            {0.78f, {240, 160, 150}},  // Sunrise.
                                            {0.86f, kDay},
                                            {1.00f, kDay}}};
  // Blend between the moments on either side of the given time.
  std::size_t next = 1;
  while (next + 1 < kMoments.size() && kMoments[next].time < time_of_day) {
    ++next;
  }
  const Moment& a = kMoments[next - 1];
  const Moment& b = kMoments[next];
  const float t =
      std::clamp((time_of_day - a.time) / (b.time - a.time), 0.0f, 1.0f);
  const auto mix = [t](std::uint8_t from, std::uint8_t to) {
    return static_cast<std::uint8_t>(
        std::lround(std::lerp(static_cast<float>(from), static_cast<float>(to), t)));
  };
  return {mix(a.color.r, b.color.r), mix(a.color.g, b.color.g),
          mix(a.color.b, b.color.b)};
}

Meadow::Meadow(std::size_t track, std::optional<Vec2> dog_start)
    : dog_start_(dog_start) {
  start_track(track);
}

void Meadow::start_track(std::size_t track) {
  if (track != track_ && !entities_.empty()) dog_start_.reset();
  track_ = track;
  phase_ = Phase::kPlaying;
  entities_.clear();
  spawned_.clear();
  critters_ = 0;
  caught_ = 0;
  tummy_aches_ = 0;
  safe_for_ = 0;
  has_run_ = false;
  paths_lead_to_ = -1;

  int litters = 0;
  entities_.push_back(make_entity(
      Kind::kDog, dog_start_.value_or(Vec2{static_cast<float>(map().start_column) * kTile,
                                           static_cast<float>(map().start_row) * kTile})));
  for (int row = 0; row < map().rows(); ++row) {
    for (int column = 0; column < map().columns(); ++column) {
      const auto place = [&](Kind kind) {
        const Rect tile = tile_rect(column, row);
        entities_.push_back(make_entity(kind, {tile.x, tile.y}));
        if (is_critter(kind)) ++critters_;
        if (kind == Kind::kBreadBag || kind == Kind::kWrappingPaper) {
          // From 80% to 120% of its kind's speed, so that they don't move as one.
          Entity& litter = entities_.back();
          litter.home = litter.position;
          litter.chase_speed = (kind == Kind::kBreadBag ? kBagSpeed : kPaperSpeed) *
                               (0.8f + 0.1f * static_cast<float>(litters++ % 5)) *
                               map().litter_speed;
        }
      };
      switch (map().at(column, row)) {
        case 'r': place(Kind::kRabbit); break;
        case 's': place(Kind::kSquirrel); break;
        case 'b': place(Kind::kBreadBag); break;
        case 'w': place(Kind::kWrappingPaper); break;
        default: break;
      }
    }
  }
  send_litter_home();
}

void Meadow::load(engine::Renderer& renderer) {
  sprites_ = renderer.load_texture("assets/sprites.png");
  look_3d_.load(renderer);
}

void Meadow::update(const engine::Input& input, double dt_seconds) {
  const float dt = static_cast<float>(dt_seconds);

  if (input.pressed(engine::Key::kTab)) is_3d_ = !is_3d_;

  is_touch_ = input.is_touch();
  if (is_menu_open_) {
    if (input.tapped()) update_menu(input.tapped_at());
    return;
  }
  if (input.tapped() && contains(menu_.open, input.tapped_at())) {
    is_menu_open_ = true;
    // Or things would shiver, as render() keeps blending from there to here.
    for (Entity& entity : entities_) entity.previous = entity.position;
    return;
  }

  if (phase_ != Phase::kPlaying &&
      (input.pressed(engine::Key::kSpace) || input.tapped())) {
    // On to the next track, back to the first, or the same one again.
    start_track(phase_ == Phase::kTrackDone ? track_ + 1
                : phase_ == Phase::kWon     ? 0
                                            : track_);
    return;
  }

  const float sun_speed = input.held(engine::Key::kSpace) ? kFastForward : 1;
  if (!is_time_fixed_) {
    time_of_day_ = std::fmod(time_of_day_ + dt * sun_speed / kDayLength, 1.0f);
  }

  find_paths_to_dog();
  for (Entity& entity : entities_) {
    entity.previous = entity.position;
    entity.age += dt;
    switch (entity.kind) {
      case Kind::kDog: update_dog(entity, input, dt); break;
      case Kind::kRabbit:
      case Kind::kSquirrel: update_critter(entity, dt); break;
      case Kind::kBreadBag:
      case Kind::kWrappingPaper: update_litter(entity, dt); break;
      case Kind::kSparkle: update_sparkle(entity, dt); break;
    }
  }

  // Only now is it safe to change the list itself. Adding to a vector can move
  // all its elements in memory, leaving the loop's `entity` reference pointing
  // at freed memory, and removing during the loop would skip or repeat some.
  entities_.insert(entities_.end(), spawned_.begin(), spawned_.end());
  spawned_.clear();
  std::erase_if(entities_, [](const Entity& entity) { return !entity.alive; });
}

void Meadow::update_dog(Entity& dog, const engine::Input& input, float dt) {
  safe_for_ = std::max(safe_for_ - dt, 0.0f);
  dog.speed = kDogSpeed;
  dog.direction = phase_ == Phase::kPlaying ? move_direction(input) : Vec2{};
  if (dog.direction.x != 0 || dog.direction.y != 0) has_run_ = true;
  walk(map(), dog, dt);
}

// Every so often, pick one of four directions or stand still for a while.
void Meadow::wander(Entity& walker, float speed) {
  if (walker.decide_in > 0) return;
  constexpr std::array<Vec2, 8> kChoices{
      {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {}, {}, {}, {}}};
  walker.direction = kChoices[rng_() % kChoices.size()];
  walker.speed = speed;
  walker.decide_in = 0.5f + static_cast<float>(rng_() % 100) / 50;
}

// Rabbits and squirrels wander until the dog comes close, then each has its own
// way of escaping.
void Meadow::update_critter(Entity& critter, float dt) {
  const Vec2 away{critter.position.x - dog().position.x,
                  critter.position.y - dog().position.y};
  const float distance = std::hypot(away.x, away.y);
  const bool scared = distance > 0 && distance < kFearDistance;

  if (critter.up_tree_for > 0) {
    critter.up_tree_for -= dt;
    // Too clever to come down while the dog is waiting underneath.
    if (scared) critter.up_tree_for = std::max(critter.up_tree_for, 0.5f);
    return;
  }

  // The dog's mouth is generous: a near miss would feel unfair.
  const Rect dog_body{
      .x = dog().position.x + 6, .y = dog().position.y + 8, .w = 36, .h = 38};
  const Rect critter_body{.x = critter.position.x + 10,
                          .y = critter.position.y + 14,
                          .w = 28,
                          .h = 30};
  if (phase_ == Phase::kPlaying && overlaps(dog_body, critter_body)) {
    critter.alive = false;
    ++caught_;
    spawned_.push_back(make_entity(Kind::kSparkle, critter.position));
    if (caught_ == critters_) {
      phase_ = track_ + 1 < kTracks.size() ? Phase::kTrackDone : Phase::kWon;
    }
    return;
  }

  critter.decide_in -= dt;
  if (!scared) {
    wander(critter, kCritterWalkSpeed);
  } else {
    critter.decide_in = 0.4f;  // Keep running for a moment once clear.
    Vec2 run{away.x / distance, away.y / distance};
    if (critter.kind == Kind::kRabbit) {
      // Zigzag: swing the direction from side to side while running.
      critter.speed = kRabbitRunSpeed;
      const float angle = 0.8f * std::sin(critter.age * 7);
      run = {run.x * std::cos(angle) - run.y * std::sin(angle),
             run.x * std::sin(angle) + run.y * std::cos(angle)};
    } else {
      // Away from the dog and towards a tree: add both, then restore length 1.
      critter.speed = kSquirrelRunSpeed;
      const Tree tree = critter.climbs_left > 0
                            ? nearest_safe_tree(map(), feet_of(critter), run)
                            : Tree{.direction = run, .distance = 1e9f};
      if (tree.distance < kClimbDistance) {
        --critter.climbs_left;
        critter.up_tree_for = kTreeSeconds;
        critter.walked = 0;
        return;
      }
      const Vec2 sum{run.x + tree.direction.x, run.y + tree.direction.y};
      const float length = std::hypot(sum.x, sum.y);
      run = {sum.x / length, sum.y / length};
    }
    critter.direction = run;
  }
  if (!walk(map(), critter, dt)) critter.decide_in = 0;  // Bumped: think again.
}

// Spreads outwards from the dog like water, one tile at a time. Whichever tile
// reached another first is the way back to the dog. One such search gives the
// shortest path from everywhere, however many things are chasing.
void Meadow::find_paths_to_dog() {
  const int start = tile_of(map(), dog().position);
  if (start == paths_lead_to_) return;  // Still right: the trees don't move.
  paths_lead_to_ = start;
  toward_dog_.assign(static_cast<std::size_t>(map().rows() * map().columns()), -1);
  toward_dog_[static_cast<std::size_t>(start)] = start;
  std::vector<int> reached{start};
  for (std::size_t i = 0; i < reached.size(); ++i) {
    // The border is all trees, so a reached tile always has four neighbors.
    for (const int step : {1, -1, map().columns(), -map().columns()}) {
      const int neighbor = reached[i] + step;
      int& toward = toward_dog_[static_cast<std::size_t>(neighbor)];
      if (toward >= 0 || is_solid(map().at(neighbor % map().columns(), neighbor / map().columns()))) {
        continue;
      }
      toward = reached[i];
      reached.push_back(neighbor);
    }
  }
}

// The position to head for: straight at the dog if nothing is in between, or else
// the next tile along the path.
Vec2 Meadow::way_to_dog(const Entity& litter) const {
  const Vec2 target = dog().position;
  if (litter.kind == Kind::kWrappingPaper) {
    // Paper tries to cut the dog off, by aiming at where it is going.
    const Vec2 ahead{target.x + dog().direction.x * 110,
                     target.y + dog().direction.y * 110};
    const float distance =
        std::hypot(target.x - litter.position.x, target.y - litter.position.y);
    if (distance > 160 && is_clear(map(), target, ahead) &&
        is_clear(map(), litter.position, ahead)) {
      return ahead;
    }
  }
  if (is_clear(map(), litter.position, target)) return target;
  const int next = toward_dog_[static_cast<std::size_t>(tile_of(map(), litter.position))];
  if (next < 0) return litter.position;  // The dog can't be reached.
  return {static_cast<float>(next % map().columns()) * kTile,
          static_cast<float>(next / map().columns()) * kTile};
}

// They set off one after another, so there is always a moment to get away.
void Meadow::send_litter_home() {
  float wait = 1;
  for (Entity& entity : entities_) {
    if (entity.chase_speed == 0) continue;
    entity.position = entity.home;
    entity.previous = entity.home;  // Or it would be drawn sliding there.
    entity.direction = {};
    entity.walked = 0;
    entity.decide_in = wait;
    wait += 0.8f;
  }
}

void Meadow::update_litter(Entity& litter, float dt) {
  if (phase_ != Phase::kPlaying) return;
  if (has_run_) litter.decide_in -= dt;  // Wait for the player to be ready.
  if (litter.decide_in <= 0) {
    const Vec2 goal = way_to_dog(litter);
    Vec2 run{goal.x - litter.position.x, goal.y - litter.position.y};
    const float distance = std::hypot(run.x, run.y);
    if (distance > 0) run = {run.x / distance, run.y / distance};
    // Keep some space between them, or they'd soon merge into a single heap.
    for (const Entity& other : entities_) {
      if (&other == &litter || other.chase_speed == 0) continue;
      const Vec2 apart{litter.position.x - other.position.x,
                       litter.position.y - other.position.y};
      const float gap = std::hypot(apart.x, apart.y);
      if (gap == 0 || gap > 50) continue;
      const float push = 0.8f * (1 - gap / 50) / gap;
      run = {run.x + apart.x * push, run.y + apart.y * push};
    }
    const float length = std::hypot(run.x, run.y);
    litter.direction = length > 0 ? Vec2{run.x / length, run.y / length} : Vec2{};
    const float gust = litter.kind == Kind::kWrappingPaper
                           ? 1 + 0.35f * std::sin(litter.age * 3)
                           : 1;
    // Never overshoot, or it would jitter around its goal.
    litter.speed = std::min(litter.chase_speed * gust, std::max(distance, 1.0f) / dt);
    walk(map(), litter, dt);
  }

  // Only the middle of the litter counts, so a narrow escape is an escape.
  const Vec2 dog_at = feet_of(dog());
  const Rect dog_feet{.x = dog_at.x - 12, .y = dog_at.y - 8, .w = 24, .h = 16};
  const Vec2 center = feet_of(litter);
  const Rect core{.x = center.x - 10, .y = center.y - 10, .w = 20, .h = 18};
  if (safe_for_ > 0 || !overlaps(dog_feet, core)) return;

  touched_by_ = litter.kind;
  safe_for_ = kSafeSeconds;
  if (++tummy_aches_ == kMaxTummyAches) {
    phase_ = Phase::kAtTheVet;
  } else {
    send_litter_home();
  }
}

void Meadow::update_sparkle(Entity& sparkle, float dt) {
  sparkle.position.y -= 60 * dt;
  if (sparkle.age > 0.4f) sparkle.alive = false;
}

void Meadow::render_flat(engine::Renderer& renderer, float alpha) const {
  // Snap to whole units: at fractional positions, pixel art shimmers and thin
  // gaps can open up between tiles.
  const auto world_rect = [alpha](const Entity& e) -> Rect {
    return {.x = std::round(std::lerp(e.previous.x, e.position.x, alpha)),
            .y = std::round(std::lerp(e.previous.y, e.position.y, alpha)),
            .w = kTile,
            .h = kTile};
  };

  // The camera is derived from the dog each frame, so it needs no state.
  const Rect dog_rect = world_rect(dog());
  engine::Camera camera{.view = renderer.view()};
  camera.center_on(
      {dog_rect.x + dog_rect.w / 2, dog_rect.y + dog_rect.h / 2}, map().size());

  // Draw back to front: each thing covers whatever was drawn before it.
  renderer.clear({});
  const std::vector<Spot> snowmen = snowman_spots(map());
  for (int row = 0; row < map().rows(); ++row) {
    for (int column = 0; column < map().columns(); ++column) {
      const Rect world = tile_rect(column, row);
      if (!camera.sees(world)) continue;
      const Rect screen = camera.to_screen(world);
      const char tile = map().at(column, row);
      // Trees have transparent corners, so they need grass underneath.
      if (tile == 'T') {
        renderer.draw_sprite(sprites_, tile_sprite('.', is_winter_), screen);
      }
      const bool snowman =
          is_winter_ && std::ranges::find(snowmen, Spot{column, row}) != snowmen.end();
      renderer.draw_sprite(sprites_, snowman ? kSnowman : tile_sprite(tile, is_winter_),
                           screen);
    }
  }

  // Whoever stands lower on the screen is nearer to us, so draw them later.
  // Sort pointers, not entities_ itself: the dog must stay first in there.
  std::vector<const Entity*> visible;
  for (const Entity& entity : entities_) {
    if (entity.up_tree_for > 0) continue;
    if (camera.sees(world_rect(entity))) visible.push_back(&entity);
  }
  std::ranges::stable_sort(
      visible, {}, [](const Entity* entity) { return entity->position.y; });
  for (const Entity* entity : visible) {
    renderer.draw_sprite(sprites_, entity_sprite(*entity),
                         camera.to_screen(world_rect(*entity)),
                         entity->facing_left);
  }

  // Lights reach further than sprites, so include those just off screen.
  renderer.set_ambient(daylight(time_of_day_));
  for (const Entity& entity : entities_) {
    const Glow glow = entity_glow(entity);
    if (glow.radius <= 0) continue;
    const Rect screen = camera.to_screen(world_rect(entity));
    const Vec2 center{screen.x + screen.w / 2, screen.y + screen.h / 2};
    const Rect reach{.x = center.x - glow.radius,
                     .y = center.y - glow.radius,
                     .w = glow.radius * 2,
                     .h = glow.radius * 2};
    if (!overlaps(reach, {.x = 0,
                          .y = 0,
                          .w = renderer.view().x,
                          .h = renderer.view().y})) {
      continue;
    }
    renderer.add_light(center, glow.radius, glow.color);
  }
}

void Meadow::render(engine::Renderer& renderer, double alpha) {
  const float blend = static_cast<float>(alpha);
  if (is_3d_) {
    look_3d_.render(renderer, track_, entities_, time_of_day_, is_winter_, blend);
  } else {
    render_flat(renderer, blend);
  }

  if (is_winter_) render_snowfall(renderer);
  render_status(renderer);
  menu_ = menu_layout(renderer.view(), renderer.safe_area());
  render_menu(renderer);
}

// Every flake falls and sways at its own pace, and starts again at the top. Their
// places follow from the time alone, so there is nothing to keep track of.
void Meadow::render_snowfall(engine::Renderer& renderer) const {
  constexpr int kFlakes = 170;
  const Vec2 view = renderer.view();
  const float seconds = dog().age;
  // In 3D nothing else dims them at night.
  const engine::Color light = is_3d_ ? daylight(time_of_day_) : engine::Color{255, 255, 255};
  const auto dim = [](std::uint8_t level) {
    return static_cast<std::uint8_t>(70 + level * 185 / 255);
  };
  const auto wrap = [](float at, float size) {
    return at - std::floor(at / size) * size;
  };
  for (int i = 0; i < kFlakes; ++i) {
    // Large flakes are nearer: they fall faster, and shift more as the dog runs.
    const float near = random_at(i, 0, 81);
    const float x = random_at(i, 1, 81) * view.x - dog().position.x * (0.6f + 0.7f * near) +
                    14 * std::sin(seconds * (0.7f + near) + static_cast<float>(i));
    const float y = random_at(i, 2, 81) * view.y - dog().position.y * (0.6f + 0.7f * near) +
                    seconds * (45 + 75 * near);
    renderer.fill_circle({wrap(x, view.x + 20) - 10, wrap(y, view.y + 20) - 10},
                         1.1f + 2.1f * near * near,
                         {dim(light.r), dim(light.g), dim(light.b)}, 0.45f + 0.4f * near);
  }
}

Meadow::MenuLayout Meadow::menu_layout(Vec2 view, const Rect& safe) {
  constexpr float kWidth = 380;
  constexpr float kHeight = 56;
  const float left = (view.x - kWidth) / 2;
  const float top = view.y / 2 - 161;
  const auto button = [&](float row) -> Rect {
    return {.x = left, .y = top + 25 + row * 72, .w = kWidth, .h = kHeight};
  };
  return {.open = {.x = view.x / 2 - 60, .y = safe.y + 6, .w = 120, .h = 44},
          .panel = {.x = left - 30, .y = top, .w = kWidth + 60, .h = 322},
          .resume = button(0),
          .day_or_night = button(1),
          .season = button(2),
          .quit = button(3)};
}

void Meadow::update_menu(Vec2 tapped_at) {
  if (contains(menu_.day_or_night, tapped_at)) {
    // Stay in the menu, so that you can see what it does and change your mind.
    time_of_day_ = is_night() ? 0 : 0.5f;
    is_time_fixed_ = true;
  } else if (contains(menu_.season, tapped_at)) {
    is_winter_ = !is_winter_;
  } else if (contains(menu_.quit, tapped_at)) {
    wants_to_quit_ = true;
  } else if (contains(menu_.resume, tapped_at) || !contains(menu_.panel, tapped_at)) {
    is_menu_open_ = false;
  }
}

void Meadow::render_menu(engine::Renderer& renderer) const {
  constexpr engine::Color kCream{255, 244, 190};
  constexpr engine::Color kBoard{52, 38, 28};
  constexpr engine::Color kButton{98, 72, 48};
  const auto button = [&](const Rect& box, const char* label, float size) {
    renderer.fill_rect(box, kButton);
    renderer.draw_text(label,
                       {box.x + box.w / 2, box.y + (box.h - 8 * size) / 2}, size,
                       kCream);
  };
  if (!is_menu_open_) {
    button(menu_.open, "Menu", 2);
    return;
  }
  renderer.fill_rect(menu_.panel, kBoard);
  button(menu_.resume, "Resume", 3);
  button(menu_.day_or_night, is_night() ? "Make it day" : "Make it night", 3);
  button(menu_.season, is_winter_ ? "Make it summer" : "Make it winter", 3);
  button(menu_.quit, "Quit", 3);
}

// The score belongs to the screen, not the world, so it ignores the camera and
// stays readable at night.
void Meadow::render_status(engine::Renderer& renderer) const {
  constexpr engine::Color kCream{255, 244, 190};
  constexpr engine::Color kAlarm{255, 130, 110};
  const Rect& safe = renderer.safe_area();
  const float middle = renderer.view().x / 2;

  // A dark edge all around keeps the text readable, even on snow.
  const auto write = [&](const std::string& text, Vec2 at, float size,
                         engine::Color color) {
    const float edge = 0.6f * size;
    for (const Vec2 shift : {Vec2{-edge, 0}, Vec2{edge, 0}, Vec2{0, -edge},
                             Vec2{0, edge}, Vec2{edge, edge * 1.6f}}) {
      renderer.draw_text(text, {at.x + shift.x, at.y + shift.y}, size, {48, 34, 26});
    }
    renderer.draw_text(text, at, size, color);
  };

  renderer.begin_overlay();
  write(
      "Caught " + std::to_string(caught_) + "/" + std::to_string(critters_),
      {safe.x + 180, safe.y + 16}, 3, kCream);
  write("Tummy aches " + std::to_string(tummy_aches_) + "/" +
                         std::to_string(kMaxTummyAches),
                     {safe.x + safe.w - 200, safe.y + 16}, 3,
                     tummy_aches_ > 0 ? kAlarm : kCream);

  if (phase_ == Phase::kPlaying) {
    if (safe_for_ > 0) {
      write(touched_by_ == Kind::kBreadBag
                             ? "Ugh, a bread bag!"
                             : "Ugh, wrapping paper!",
                         {middle, safe.y + 90}, 3, kAlarm);
    }
    if (!has_run_) {
      write(
          "Track " + std::to_string(track_ + 1) + ": " + std::string(map().name),
          {middle, safe.y + 90}, 4, kCream);
      write(is_touch_ ? "Drag anywhere to run" : "Arrows or WASD to run",
                         {middle, safe.y + 140}, 2, kCream);
    }
    return;
  }
  std::string title = "Good dog!";
  std::string next = " to play again";
  if (phase_ == Phase::kTrackDone) {
    title = "Track " + std::to_string(track_ + 1) + " done!";
    next = " for " + std::string(kTracks[track_ + 1].name);
  } else if (phase_ == Phase::kAtTheVet) {
    title = "Off to the vet!";
    next = " to try this track again";
  }
  write(title, {middle, 130}, 6,
                     phase_ == Phase::kAtTheVet ? kAlarm : kCream);
  write((is_touch_ ? "Tap" : "Press Space") + next, {middle, 195}, 3,
                     kCream);
}

}  // namespace game
